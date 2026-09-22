"""Summarize one completed PerformanceLogs session. Python standard library only."""
import argparse
import csv
import math
from collections import Counter
from pathlib import Path
from statistics import mean

COLUMNS = ["frame_ms", "update_ms", "collect_ms", "flush_ms", "post_ms", "hud_ms", "swap_ms",
           "draw_total", "upload_bytes", "geometry_build_ms", "disk_read_ms", "disk_write_ms", "static_batch_ms"]
TOTALS = ["static_batch_rebuilds", "chunk_builds", "model_builds", "disk_hits", "disk_misses",
          "disk_invalid", "disk_writes", "disk_errors"]


def percentile(values, fraction):
    ordered = sorted(values)
    return ordered[max(0, math.ceil(len(ordered) * fraction) - 1)]


def main():
    parser = argparse.ArgumentParser(description="완료된 성능 로그 세션을 Markdown 보고서로 요약합니다.")
    parser.add_argument("prefix", help="_frames_0.csv 앞까지의 세션 경로")
    args = parser.parse_args()
    prefix = Path(args.prefix)
    sources = sorted(prefix.parent.glob(prefix.name + "_frames_*.csv"),
                     key=lambda p: int(p.stem.rsplit("_", 1)[1]))
    if not sources:
        parser.error("해당 세션의 프레임 CSV가 없습니다.")
    with sources[0].open(encoding="utf-8", newline="") as stream:
        available = csv.DictReader(stream).fieldnames or []
    columns = COLUMNS + [key for key in ["nav_ms", "nav_nodes", "collision_index_ms"] if key in available]
    samples = {key: [] for key in columns}
    totals, settings = Counter(), Counter()
    warm_frames, warm_draws = [], []
    slowest = []
    seen_epochs = set()
    count, ignored, last_frame, gaps, dropped = 0, 0, 0, 0, 0
    for source in sources:
        with source.open(encoding="utf-8", newline="") as stream:
            reader = csv.DictReader(stream)
            required = set(columns + TOTALS + ["frame", "epoch", "session_s", "width", "height", "zoom",
                           "post", "bloom", "edge_blur", "vignette", "paused", "world_seed"])
            if not required.issubset(reader.fieldnames or []):
                parser.error(f"지원하지 않는 CSV 스키마: {source}")
            for row in reader:
                try:
                    values = {key: float(row[key]) for key in columns + TOTALS}
                    number, epoch = int(row["frame"]), int(row["epoch"])
                    session = float(row["session_s"])
                    dropped_count = int(row.get("log_dropped_total", "0"))
                    if number <= last_frame or not all(math.isfinite(v) and v >= 0 for v in values.values()):
                        raise ValueError("invalid frame")
                    config = tuple(row[key] for key in ["width", "height", "zoom", "post", "bloom",
                                   "edge_blur", "vignette", "paused", "world_seed"])
                    if any(value is None for value in config):
                        raise ValueError("incomplete frame")
                except (ValueError, TypeError, KeyError):
                    ignored += 1
                    continue
                gaps += number - last_frame - 1
                dropped = max(dropped, dropped_count)
                last_frame = number
                count += 1
                totals.update({key: int(values[key]) for key in TOTALS})
                settings[config] += 1
                first_in_epoch = epoch not in seen_epochs
                seen_epochs.add(epoch)
                if first_in_epoch:
                    # Visibility resets can produce an incomplete first frame interval.
                    continue
                for key in columns:
                    samples[key].append(values[key])
                if (session >= 5 and values["static_batch_rebuilds"] == 0 and values["model_builds"] == 0
                        and values["chunk_builds"] == 0 and row["paused"] == "0"):
                    warm_frames.append(values["frame_ms"])
                    warm_draws.append(values["draw_total"])
                slowest.append((values["frame_ms"], number, values["update_ms"], values["collect_ms"],
                                values["flush_ms"], values["hud_ms"], values["swap_ms"],
                                values["static_batch_rebuilds"], values["model_builds"]))
                slowest.sort(reverse=True)
                del slowest[10:]
    if not samples["frame_ms"] or sum(samples["frame_ms"]) == 0:
        parser.error("분석할 완전한 프레임 간격이 부족합니다.")
    lines = ["# 성능 로그 분석", "", f"세션: `{prefix.name}`", "",
             f"유효 행 {count}개, 읽지 못한 행 {ignored}개. 각 표시 구간(epoch)의 첫 간격은 통계에서 제외했습니다.", "",
             f"프레임 번호 공백 {gaps}개, 기록된 로그 패킷 누락 누계 {dropped}개. 누락이 있으면 통계는 남아 있는 표본에 한정됩니다.", "",
             "CPU 경과 시간이며 GPU 실행 시간을 의미하지 않습니다. 서로 다른 설정의 결과는 직접 비교하지 마세요.", "",
             "## 전체 프레임", "",
             f"관측 FPS: {1000 / mean(samples['frame_ms']):.2f} (남아 있는 프레임 간격 표본의 평균 역수)", "",
             "| 항목 | 평균 | p50 | p95 | 최대 |", "| --- | ---: | ---: | ---: | ---: |"]
    for key in columns:
        values = samples[key]
        lines.append(f"| {key} | {mean(values):.3f} | {percentile(values, .5):.3f} | {percentile(values, .95):.3f} | {max(values):.3f} |")
    lines += ["", "ms 접미사는 밀리초, upload_bytes는 바이트, draw_total은 호출 횟수입니다.", "",
              "## 안정 구간", "", "시작 5초 이후·비일시정지·해당 프레임 캐시 생성 및 정적 배치 재구성 없음으로 선별합니다. 이동·전투 부하는 포함됩니다.", ""]
    if warm_frames:
        lines += [f"프레임 {len(warm_frames)}개 / FPS {1000 / mean(warm_frames):.2f} / "
                  f"간격 p95 {percentile(warm_frames, .95):.3f} ms / DrawCall 평균 {mean(warm_draws):.2f}"]
    else:
        lines += ["해당 구간이 없습니다."]
    lines += ["", "## 캐시 누계", "", "| 항목 | 횟수 |", "| --- | ---: |"]
    lines += [f"| {key} | {totals[key]} |" for key in TOTALS]
    lines += ["", "## 실행 설정 구간", "", "| 너비/높이/줌/후처리/블룸/가장자리 흐림/비넷/일시정지/시드 | 행 수 |", "| --- | ---: |"]
    lines += [f"| {' / '.join(config)} | {frames} |" for config, frames in settings.items()]
    lines += ["", "## 가장 긴 프레임 10개", "",
              "| 프레임 간격 ms | 프레임 | 갱신 ms | 수집 ms | 배치 제출 ms | HUD ms | 화면 교체 ms | 배치 재구성 | 모델 생성 |",
              "| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |"]
    lines += ["| " + " | ".join(f"{v:.3f}" if isinstance(v, float) else str(v) for v in item) + " |" for item in slowest]
    lines += ["", "## 해석", "", "- 갱신 시간이 크면 경로 탐색·충돌 인덱스·Actor 검색을 분리 측정합니다.",
              "- 배치 재구성 프레임의 flush_ms와 upload_bytes가 함께 증가하면 스트리밍에 따른 전체 배치 업로드 비용을 확인합니다.",
              "- HUD 시간이 크면 별도 기록한 글리프 호출 수와 함께 확인합니다.",
              "- 화면 교체 시간이 크다는 사실만으로 GPU 병목이라고 단정하지 않습니다. 수직 동기화·드라이버 대기 등을 함께 확인합니다.",
              "- GPU 시간은 별도 타이머 쿼리나 GPU 프로파일러로 측정해야 합니다.", ""]
    output = prefix.with_name(prefix.name + "_analysis.md")
    output.write_text("\n".join(lines), encoding="utf-8")
    print(output)


if __name__ == "__main__":
    main()
