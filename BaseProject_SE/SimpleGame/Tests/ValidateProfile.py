"""Validate the standalone profiler contract log, including nesting and its JSON schema."""
import json
import sys
from pathlib import Path

records = [json.loads(line) for p in Path(sys.argv[1]).glob("profile-*.jsonl")
           for line in p.read_text(encoding="utf-8").splitlines()]
session = [r["session_id"] for r in records if r["type"] == "session"][-1]
records = [r for r in records if r.get("session_id") == session]
frames = [r for r in records if r["type"] == "frame"]
assert len(frames) >= 60, "Unexpected logging loss"
assert all(r["schema_version"] == 1 for r in records)
assert len({f["frame_id"] for f in frames}) == len(frames)
for frame in frames:
    assert frame["level_id"] == "test_level" and frame["seed"] == 1234
    metrics = frame["metrics"]
    parent, child = metrics["test.parent"], metrics["test.child"]
    assert parent["calls"] == child["calls"] == 1
    assert parent["inclusive_ms"] >= child["inclusive_ms"] > 0
    assert abs(parent["inclusive_ms"] - parent["exclusive_ms"] - child["inclusive_ms"]) < 0.00001
    assert metrics["test.counter_count"]["value"] == 7
assert any("memory.private_bytes" in f["metrics"] for f in frames)
assert any(r["type"] == "session_end" for r in records)
print("Profiler schema, nested scopes, counters, memory samples and shutdown: passed")
