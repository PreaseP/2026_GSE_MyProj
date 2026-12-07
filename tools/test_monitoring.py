"""Exercise real C++ JSON, receiver validation, stale sequence handling and HTTP routes."""
import argparse
import copy
import importlib.util
import json
import subprocess
import threading
import unittest
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("monitor_server", ROOT / "monitoring/server.py")
monitor = importlib.util.module_from_spec(spec)
spec.loader.exec_module(monitor)


class MonitoringTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        output = subprocess.check_output([SNAPSHOT_EXE], encoding="utf-8")
        cls.initial, cls.updated, cls.ending = [json.loads(line) for line in output.splitlines()]

    def setUp(self):
        self.server = monitor.make_server(0)
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()
        self.url = f"http://127.0.0.1:{self.server.server_port}"

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()
        self.thread.join()

    def request(self, path="/api/snapshot", data=None, headers=None):
        body = None if data is None else (data if isinstance(data, bytes) else json.dumps(data).encode())
        request = urllib.request.Request(self.url + path, data=body, headers=headers or (
            {"Content-Type": "application/json"} if body is not None else {}))
        try:
            with urllib.request.urlopen(request, timeout=3) as response:
                return response.status, response.read()
        except urllib.error.HTTPError as error:
            return error.code, error.read()

    def test_real_cpp_snapshot(self):
        for snapshot in (self.initial, self.updated):
            monitor.validate_snapshot(snapshot)
            self.assertEqual(snapshot["world"]["seed"], "18446744073709551615")
            self.assertEqual(snapshot["session_id"], 'test-"\\\n')
            self.assertEqual(len(snapshot["towns"]), 7)
            self.assertEqual(len(snapshot["entities"]), 281)
            self.assertEqual(sum(e["job"] == "monster" for e in snapshot["entities"]), 70)
            self.assertEqual(sum(e["job"] not in {"monster", "player"} for e in snapshot["entities"]), 210)
            self.assertEqual(snapshot["towns"][0]["name"], "새벽 정비촌")
            self.assertEqual(snapshot["entities"][1]["name"], "Ethan Carter")
            self.assertEqual(len({e["name"] for e in snapshot["entities"]}), 281)
            self.assertTrue(all(isinstance(e["id"], str) for e in snapshot["entities"]))
        self.assertTrue(self.updated["world"]["paused"])
        self.assertGreater(self.updated["world"]["trades"], 0)
        self.assertEqual({e["id"]: e["name"] for e in self.initial["entities"]},
                         {e["id"]: e["name"] for e in self.updated["entities"]})
        legacy = copy.deepcopy(self.initial)
        for entity in legacy["entities"]:
            del entity["name"]
        monitor.validate_snapshot(legacy)

    def test_post_ending_snapshot(self):
        self.assertEqual(self.request(data=self.ending)[0], 200)
        snapshot = json.loads(self.request()[1])["snapshot"]
        self.assertTrue(snapshot["world"]["ending_complete"])
        self.assertEqual(snapshot["world"]["city_minute"], 480)
        self.assertEqual(snapshot["world"]["player_stage"], "prototype.city_hospital")
        arrivals = [entity for entity in snapshot["entities"] if entity["external_arrival"]]
        self.assertEqual(len(arrivals), 1)
        self.assertEqual(arrivals[0]["home_town"], 2)

    def test_accept_and_reject_without_losing_latest(self):
        self.assertIsNone(json.loads(self.request()[1])["snapshot"])
        self.assertEqual(self.request(data=self.initial)[0], 200)
        self.assertEqual(self.request(data=self.initial)[0], 400)
        self.assertEqual(self.request(data=b"{invalid")[0], 400)
        bad = copy.deepcopy(self.updated)
        bad["entities"][0]["health"] = -1
        self.assertEqual(self.request(data=bad)[0], 400)
        self.assertEqual(json.loads(self.request()[1])["snapshot"]["sequence"], 1)
        self.assertEqual(self.request(data=self.updated)[0], 200)
        packet = json.loads(self.request()[1])
        self.assertEqual(packet["revision"], 2)
        self.assertIsInstance(packet["received_at_ms"], int)
        restarted = copy.deepcopy(self.initial)
        restarted["session_id"] = "new-game-session"
        self.assertEqual(self.request(data=restarted)[0], 200)

    def test_validation_and_route_limits(self):
        # These headers are rejected before reading the body. Keep the body tiny
        # so an intentional early close cannot race a multi-packet client send.
        self.assertEqual(self.request(data=b"{}", headers={"Content-Type": "text/plain"})[0], 415)
        self.assertEqual(self.request(data=b"{}", headers={"Content-Type": "application/json", "Origin": "https://unrelated.example"})[0], 403)
        self.assertEqual(self.request(data=b"{}", headers={"Content-Type": "application/json", "Content-Length": str(monitor.MAX_BODY + 1)})[0], 413)
        self.assertEqual(self.request("/../SimpleGame/SimpleGame.cpp")[0], 404)
        for asset in ("/", "/dashboard.css", "/dashboard.js"):
            self.assertEqual(self.request(asset)[0], 200)
        for mutate in (
            lambda value: value.update(schema_version=True),
            lambda value: value["entities"].append(copy.deepcopy(value["entities"][0])),
            lambda value: value["entities"][0].update(home_town=999),
            lambda value: value["entities"][0]["weights"].update(greed=2),
            lambda value: value["entities"][0].update(name="   "),
            lambda value: value["entities"][0].update(name=123),
            lambda value: value["world"].update(time_seconds=float("nan")),
            lambda value: value["world"].update(ending_complete=1),
            lambda value: value["world"].update(city_minute=1440),
            lambda value: value["world"].update(player_stage=" "),
            lambda value: value["entities"][1].update(external_arrival=1),
            lambda value: value["houses"][1].update(owner_id=value["houses"][0]["owner_id"]),
            lambda value: value["entities"][1].update(house_id=9999),
            lambda value: value["entities"][1].update(mail_id="missing"),
            lambda value: value["towns"][0]["known_reports"][0].update(observed_at=9999),
        ):
            bad = copy.deepcopy(self.initial)
            mutate(bad)
            self.assertEqual(self.request(data=bad)[0], 400)


    def test_housing_and_delayed_news(self):
        self.assertEqual(len(self.initial["houses"]), 280)
        self.assertEqual(sum(h["owner_id"] is not None for h in self.initial["houses"]), 210)
        self.assertEqual(sum(e["job"] == "courier" for e in self.initial["entities"]), 14)
        self.assertTrue(all(len(t["known_reports"]) == 1 for t in self.initial["towns"]))
        self.assertEqual(self.initial["letters"], [])
        self.assertGreater(self.updated["world"]["letters_delivered"], 0)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--snapshot-exe", required=True)
    args = parser.parse_args()
    SNAPSHOT_EXE = str(Path(args.snapshot_exe).resolve())
    unittest.main(argv=[__file__], verbosity=2)
