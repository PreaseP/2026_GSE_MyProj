"""Local JSON receiver and dashboard. Python 3 standard library only."""
import argparse
import json
import math
import threading
import time
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parent
MAX_BODY = 2 * 1024 * 1024
JOBS = {"hunter", "merchant", "raider", "seeker", "monster", "player", "courier"}
ACTIVITIES = {"travel", "hunt", "raid", "trade", "rest", "reflect", "dead",
              "home", "deliver", "return_home", "migrate"}


def number(value, name, minimum=None, integer=False):
    if (isinstance(value, bool) or not isinstance(value, (float, int))
            or not math.isfinite(value) or (integer and not isinstance(value, int))
            or (minimum is not None and value < minimum)):
        raise ValueError(f"{name}: 유효한 숫자가 필요합니다")


def position(value):
    if not isinstance(value, dict):
        raise ValueError("position: x/y 객체가 필요합니다")
    number(value.get("x"), "position.x")
    number(value.get("y"), "position.y")


def validate_snapshot(data):
    if (not isinstance(data, dict) or data.get("type") != "world_snapshot"
            or type(data.get("schema_version")) is not int or data["schema_version"] != 1):
        raise ValueError("type=world_snapshot, schema_version=1이 필요합니다")
    session = data.get("session_id")
    if not isinstance(session, str) or not 1 <= len(session) <= 128:
        raise ValueError("session_id 문자열이 필요합니다")
    number(data.get("sequence"), "sequence", 0, True)
    number(data.get("sent_at_ms"), "sent_at_ms", 0)
    world = data.get("world")
    if not isinstance(world, dict) or not isinstance(world.get("seed"), str):
        raise ValueError("world.seed 문자열이 필요합니다")
    number(world.get("time_seconds"), "world.time_seconds", 0)
    for key in ("paused", "pk"):
        if not isinstance(world.get(key), bool):
            raise ValueError(f"world.{key}: boolean이 필요합니다")
    for key in ("trades", "respawns"):
        number(world.get(key), f"world.{key}", 0, True)
    if "ending_complete" in world and not isinstance(world["ending_complete"], bool):
        raise ValueError("world.ending_complete: boolean이 필요합니다")
    if "city_minute" in world:
        number(world["city_minute"], "world.city_minute", 0, True)
        if world["city_minute"] >= 1440:
            raise ValueError("world.city_minute: 0~1439가 필요합니다")
    if "player_stage" in world:
        stage = world["player_stage"]
        if not isinstance(stage, str) or not stage.strip() or len(stage) > 80:
            raise ValueError("world.player_stage: 1~80자 문자열이 필요합니다")
    towns, entities = data.get("towns"), data.get("entities")
    if not isinstance(towns, list) or not 1 <= len(towns) <= 100:
        raise ValueError("towns: 마을 배열(1~100)이 필요합니다")
    if not isinstance(entities, list) or len(entities) > 10000:
        raise ValueError("entities: 인물 배열(최대 10000)이 필요합니다")
    town_ids = set()
    for town in towns:
        if not isinstance(town, dict):
            raise ValueError("town: 객체가 필요합니다")
        number(town.get("id"), "town.id", 0, True)
        if town["id"] in town_ids:
            raise ValueError("마을 ID가 중복되었습니다")
        town_ids.add(town["id"])
        if not isinstance(town.get("name"), str) or not 1 <= len(town["name"]) <= 100:
            raise ValueError("town.name 문자열이 필요합니다")
        position(town.get("position"))
        for key in ("gold", "stock", "price"):
            number(town.get(key), f"town.{key}", 0, True)
    entity_ids = set()
    for entity in entities:
        if not isinstance(entity, dict):
            raise ValueError("entity: 객체가 필요합니다")
        identifier = entity.get("id")
        if not isinstance(identifier, str) or not 1 <= len(identifier) <= 64 or identifier in entity_ids:
            raise ValueError("인물 ID는 중복 없는 문자열이어야 합니다")
        entity_ids.add(identifier)
        if "name" in entity and (not isinstance(entity["name"], str)
                                 or not entity["name"].strip() or len(entity["name"]) > 100):
            raise ValueError("인물 이름은 1~100자 문자열이어야 합니다")
        if entity.get("job") not in JOBS or entity.get("activity") not in ACTIVITIES:
            raise ValueError("지원하지 않는 직업 또는 활동입니다")
        if not isinstance(entity.get("alive"), bool):
            raise ValueError("entity.alive: boolean이 필요합니다")
        if "external_arrival" in entity and not isinstance(entity["external_arrival"], bool):
            raise ValueError("entity.external_arrival: boolean이 필요합니다")
        for key in ("home_town", "market_town", "current_town"):
            number(entity.get(key), f"entity.{key}", -1 if key == "current_town" else 0, True)
            if entity[key] not in town_ids and not (key == "current_town" and entity[key] == -1):
                raise ValueError("존재하지 않는 마을을 참조합니다")
        position(entity.get("position"))
        position(entity.get("destination"))
        number(entity.get("health"), "health", 0)
        number(entity.get("max_health"), "max_health", .001)
        if entity["health"] > entity["max_health"] + .01:
            raise ValueError("체력이 최대 체력을 초과합니다")
        for key in ("gold", "cargo", "insight", "kills", "weapon"):
            number(entity.get(key), key, 0, True)
        number(entity.get("hostile_seconds"), "hostile_seconds", 0)
        weights = entity.get("weights")
        if not isinstance(weights, dict):
            raise ValueError("weights 객체가 필요합니다")
        for key in ("greed", "violence", "wisdom"):
            number(weights.get(key), f"weights.{key}", 0)
            if weights[key] > 1:
                raise ValueError("성향 가중치는 0~1이어야 합니다")
    validate_settlements(data, town_ids, entity_ids)
    events = data.get("events")
    if not isinstance(events, list) or len(events) > 100 or any(
            not isinstance(event, str) or len(event) > 1000 for event in events):
        raise ValueError("events: 문자열 배열이 필요합니다")
    return data


def validate_settlements(data, town_ids, entity_ids):
    def town_ref(value, name, optional=False):
        number(value, name, -1 if optional else 0, True)
        if value not in town_ids and not (optional and value == -1):
            raise ValueError(f"{name}: 존재하지 않는 마을입니다")

    def reports(values):
        if not isinstance(values, list) or len(values) > len(town_ids):
            raise ValueError("소식 배열이 필요합니다")
        seen = set()
        for report in values:
            if not isinstance(report, dict):
                raise ValueError("소식 객체가 필요합니다")
            town_ref(report.get("town_id"), "news.town_id")
            if report["town_id"] in seen:
                raise ValueError("소식의 마을이 중복되었습니다")
            seen.add(report["town_id"])
            for key in ("residents", "gold", "stock", "price"):
                number(report.get(key), f"news.{key}", 0, True)
            for key in ("safety", "learning"):
                number(report.get(key), f"news.{key}", 0)
                if report[key] > 1:
                    raise ValueError("소식의 성향 값은 0~1이어야 합니다")
            number(report.get("observed_at"), "news.observed_at", 0)
            if report["observed_at"] > data["world"]["time_seconds"] + .01:
                raise ValueError("미래 시각의 소식입니다")

    for key in ("letters_delivered", "migrations"):
        if key in data["world"]:
            number(data["world"][key], key, 0, True)
    for town in data["towns"]:
        if "half_extent" in town:
            number(town["half_extent"], "half_extent", 1)
        if "housing_capacity" in town:
            number(town["housing_capacity"], "housing_capacity", 0, True)
        if "known_reports" in town:
            reports(town["known_reports"])
    houses = data.get("houses", [])
    if not isinstance(houses, list) or len(houses) > 10000:
        raise ValueError("주택 배열이 필요합니다")
    house_ids, owners = set(), set()
    for house in houses:
        if not isinstance(house, dict):
            raise ValueError("주택 객체가 필요합니다")
        number(house.get("id"), "house.id", 0, True)
        town_ref(house.get("town_id"), "house.town_id")
        if house["id"] in house_ids:
            raise ValueError("주택 ID가 중복되었습니다")
        house_ids.add(house["id"])
        position(house.get("position"))
        position(house.get("entrance"))
        for key in ("owner_id", "reserved_by"):
            if house.get(key) is not None and (not isinstance(house[key], str) or house[key] not in entity_ids):
                raise ValueError("주택이 존재하지 않는 인물을 참조합니다")
        if house.get("owner_id") is not None:
            if house["owner_id"] in owners or house.get("reserved_by") is not None:
                raise ValueError("주택 소유·예약 상태가 중복되었습니다")
            owners.add(house["owner_id"])
    for entity in data["entities"]:
        if "house_id" in entity:
            number(entity["house_id"], "house_id", -1, True)
            if entity["house_id"] != -1:
                house = next((h for h in houses if h["id"] == entity["house_id"]), None)
                if not house or house.get("owner_id") != entity["id"] or house["town_id"] != entity["home_town"]:
                    raise ValueError("인물의 주택 소유 관계가 일치하지 않습니다")
        if "migration_target" in entity:
            town_ref(entity["migration_target"], "migration_target", True)
        if "known_towns" in entity:
            known = entity["known_towns"]
            if not isinstance(known, list) or len(known) > len(town_ids):
                raise ValueError("알고 있는 마을 배열이 필요합니다")
            for town in known:
                town_ref(town, "known_towns")
            if len(set(known)) != len(known):
                raise ValueError("알고 있는 마을이 중복되었습니다")
    letters = data.get("letters", [])
    if not isinstance(letters, list) or len(letters) > 128:
        raise ValueError("편지 배열은 최대 128개입니다")
    letter_ids = set()
    for letter in letters:
        if not isinstance(letter, dict) or not isinstance(letter.get("id"), str) or not letter["id"]:
            raise ValueError("편지 ID 문자열이 필요합니다")
        if (len(letter["id"]) > 64 or letter["id"] in letter_ids
                or not isinstance(letter.get("courier_id"), str) or letter["courier_id"] not in entity_ids):
            raise ValueError("편지 ID 또는 전령을 확인하세요")
        letter_ids.add(letter["id"])
        town_ref(letter.get("origin"), "letter.origin")
        town_ref(letter.get("destination"), "letter.destination")
        number(letter.get("sent_at"), "sent_at", 0)
        number(letter.get("delivered_at"), "delivered_at", -1)
        if letter["delivered_at"] != -1 and letter["delivered_at"] < letter["sent_at"]:
            raise ValueError("편지 도착 시각이 발송보다 빠릅니다")
        reports(letter.get("reports"))
    for entity in data["entities"]:
        if "mail_id" in entity and (not isinstance(entity["mail_id"], str) or
                                     (entity["mail_id"] != "0" and entity["mail_id"] not in letter_ids)):
            raise ValueError("보유 편지 참조가 잘못되었습니다")


class SnapshotStore:
    def __init__(self):
        self.lock = threading.Lock()
        self.snapshot = None
        self.received_at_ms = None
        self.revision = 0

    def accept(self, snapshot):
        validate_snapshot(snapshot)
        with self.lock:
            if (self.snapshot and self.snapshot["session_id"] == snapshot["session_id"]
                    and snapshot["sequence"] <= self.snapshot["sequence"]):
                raise ValueError("같은 세션의 이전/중복 sequence는 수신하지 않습니다")
            self.snapshot = snapshot
            self.received_at_ms = int(time.time() * 1000)
            self.revision += 1
            return self.revision

    def read(self):
        with self.lock:
            return {"revision": self.revision, "received_at_ms": self.received_at_ms, "snapshot": self.snapshot}


class Handler(BaseHTTPRequestHandler):
    def log_message(self, format, *args):
        pass

    def reply(self, status, body, content_type="application/json; charset=utf-8"):
        payload = body if isinstance(body, bytes) else json.dumps(body, ensure_ascii=False, allow_nan=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(payload)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.end_headers()
        try:
            self.wfile.write(payload)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def do_GET(self):
        path = urlsplit(self.path).path
        if path == "/api/snapshot":
            self.reply(200, self.server.store.read())
            return
        assets = {"/": ("index.html", "text/html; charset=utf-8"),
                  "/index.html": ("index.html", "text/html; charset=utf-8"),
                  "/dashboard.js": ("dashboard.js", "text/javascript; charset=utf-8"),
                  "/dashboard.css": ("dashboard.css", "text/css; charset=utf-8")}
        if path not in assets:
            self.reply(404, {"error": "경로를 찾을 수 없습니다"})
            return
        name, mime = assets[path]
        self.reply(200, (ROOT / name).read_bytes(), mime)

    def do_POST(self):
        if urlsplit(self.path).path != "/api/snapshot":
            self.reply(404, {"error": "경로를 찾을 수 없습니다"})
            return
        # Prevent browser pages on other origins from publishing to the local receiver.
        origin = self.headers.get("Origin")
        if origin and origin not in {f"http://127.0.0.1:{self.server.server_port}",
                                     f"http://localhost:{self.server.server_port}"}:
            self.reply(403, {"error": "다른 Origin의 전송은 허용하지 않습니다"})
            return
        if self.headers.get_content_type() != "application/json":
            self.reply(415, {"error": "Content-Type: application/json이 필요합니다"})
            return
        try:
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 < length <= MAX_BODY:
                self.reply(413, {"error": f"본문은 1~{MAX_BODY} 바이트여야 합니다"})
                return
            self.connection.settimeout(2)
            payload = self.rfile.read(length)
            if len(payload) != length:
                raise ValueError("본문이 완전하지 않습니다")
            data = json.loads(payload, parse_constant=lambda value: (_ for _ in ()).throw(ValueError(value)))
            revision = self.server.store.accept(data)
        except (ValueError, TypeError, OverflowError, RecursionError, TimeoutError, OSError) as error:
            self.reply(400, {"error": str(error)})
            return
        self.reply(200, {"accepted": True, "revision": revision})


def make_server(port=8765):
    server = ThreadingHTTPServer(("127.0.0.1", port), Handler)
    server.daemon_threads = True
    server.store = SnapshotStore()
    return server


def main():
    parser = argparse.ArgumentParser(description="게임 상태 JSON 수신 및 로컬 HTML 모니터링")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--open", action="store_true", help="기본 브라우저 열기")
    args = parser.parse_args()
    try:
        server = make_server(args.port)
    except OSError as error:
        parser.exit(1, f"서버 시작 실패: {error}\n")
    url = f"http://127.0.0.1:{server.server_port}"
    print(f"모니터링: {url}\nJSON 수신: POST {url}/api/snapshot\n종료: Ctrl+C", flush=True)
    if args.open:
        webbrowser.open(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
