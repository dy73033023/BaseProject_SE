"""Read the latest profiling session and emit an AI-readable performance summary.

Usage: python Tests/SummarizeProfile.py ../x64/Release/Profiles/SimpleGame
No third-party dependencies. CPU and GPU timings are deliberately kept separate.
"""
import argparse
import collections
import json
import math
from pathlib import Path


def distribution(values):
    values = sorted(values)
    if not values:
        return None
    return {
        "samples": len(values),
        "mean_ms": sum(values) / len(values),
        "p50_ms": values[math.ceil(len(values) * 0.50) - 1],
        "p95_ms": values[math.ceil(len(values) * 0.95) - 1],
        "p99_ms": values[math.ceil(len(values) * 0.99) - 1],
        "max_ms": values[-1],
        "over_16_67_ms_count": sum(v > 1000 / 60 for v in values),
    }


def summarize(directory, warmup):
    records, malformed = [], 0
    for path in sorted(Path(directory).glob("profile-*.jsonl"), key=lambda p: p.stat().st_mtime_ns):
        for line in path.read_text(encoding="utf-8").splitlines():
            try:
                record = json.loads(line)
                if record.get("schema_version") == 1:
                    records.append(record)
            except json.JSONDecodeError:
                malformed += 1  # A live/crashed process may leave its final line incomplete.
    sessions = [r["session_id"] for r in records if r.get("type") == "session" and "session_id" in r]
    if not sessions:
        raise ValueError("No schema-v1 profiling session found")
    session = sessions[-1]
    records = [r for r in records if r.get("session_id") == session]
    frames = sorted((r for r in records if r["type"] == "frame"), key=lambda r: r["frame_id"])
    groups = collections.defaultdict(list)
    for frame in frames:
        groups[(frame["level_id"], frame["phase"])].append(frame)
    gpu = {r["frame_id"]: r for r in records if r["type"] == "gpu"}
    result = {
        "schema_version": 1,
        "session_id": session,
        "metadata": {k: v for r in records for k, v in r.get("metadata", {}).items()},
        "build": next(r.get("build") for r in records if r["type"] == "session"),
        "warmup_frames_excluded_per_group": warmup,
        "malformed_lines_all_files": malformed,
        "dropped_records_total": max((r.get("dropped_records_total", 0) for r in records), default=0),
        "interpretation": "CPU scopes nest; rank exclusive_ms, do not sum inclusive_ms. GPU timestamps may overlap CPU work. Missing GPU samples are not zero.",
        "groups": [],
    }
    for (level, phase), samples in groups.items():
        samples = samples[warmup:]
        if not samples:
            continue
        names = {k for f in samples for k in f["metrics"]}
        costs = []
        for name in names:
            metrics = [f["metrics"].get(name, {}) for f in samples]
            inclusive = [m.get("inclusive_ms", 0) for m in metrics]
            if not any(inclusive):
                continue
            costs.append({
                "scope": name,
                "mean_exclusive_ms": sum(m.get("exclusive_ms", 0) for m in metrics) / len(samples),
                "inclusive": distribution(inclusive),
                "max_single_call_ms": max(m.get("max_call_ms", 0) for m in metrics),
            })
        counters = {
            name: {
                "mean_value_per_frame": sum(f["metrics"].get(name, {}).get("value", 0) for f in samples) / (sum(name in f["metrics"] for f in samples) if name.startswith("memory.") else len(samples)),
                "sampled_frame_count": sum(name in f["metrics"] for f in samples),
                "max_value_per_frame": max(f["metrics"].get(name, {}).get("value", 0) for f in samples),
            }
            for name in names if name.endswith(("_count", "_bytes"))
        }
        matched_gpu = [gpu[f["frame_id"]] for f in samples if f["frame_id"] in gpu]
        result["groups"].append({
            "level_id": level, "phase": phase,
            "seeds": sorted({f["seed"] for f in samples}),
            "frame_cpu_wall": distribution([f["frame_cpu_wall_ms"] for f in samples]),
            "frame_interval": distribution([f["frame_interval_ms"] for f in samples if f["frame_interval_ms"] > 0]),
            "cpu_wall_excluding_present": distribution([
                max(0, f["frame_cpu_wall_ms"] - f["metrics"].get("frame.present_wait", {}).get("inclusive_ms", 0))
                for f in samples]),
            "gpu_total": distribution([sum(m["value"] for m in r["metrics"].values()) for r in matched_gpu]),
            "gpu_missing_sample_count": len(samples) - len(matched_gpu),
            "profiler_previous_enqueue": distribution([f["profiler_previous_enqueue_ms"] for f in samples]),
            "top_cpu_scopes": sorted(costs, key=lambda c: c["mean_exclusive_ms"], reverse=True)[:15],
            "counters": counters,
        })
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory")
    parser.add_argument("--warmup", type=int, default=30)
    args = parser.parse_args()
    if args.warmup < 0:
        parser.error("--warmup must be non-negative")
    print(json.dumps(summarize(args.directory, args.warmup), ensure_ascii=False, indent=2))
