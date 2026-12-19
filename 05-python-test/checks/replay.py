"""Recompute sample counts and quantiles from archived request events."""
import json
from pathlib import Path

ROOT = Path("evidence/sim")


def replay(path):
    data = json.loads(path.read_text(encoding="utf8"))
    events = [json.loads(line) for line in path.with_name("trace.jsonl").read_text(
        encoding="utf8").splitlines()]
    assert data["target_mode"] == "SIMULATED"
    assert path.with_name("report.md").read_text(encoding="utf8").startswith("target_mode: SIMULATED")
    for number, event in enumerate(events, 1):
        assert event["seq"] == number and event["target_mode"] == "SIMULATED"
        for direction in ("tx", "rx"):
            raw = bytes.fromhex(event[direction + "_hex"])
            assert repr(raw)[2:-1] == event[direction + "_ascii"]
    samples = [e for e in events if e["phase"] == "stress" and e["action"] == "request"]
    assert [e["case"] for e in samples] == [f"stress-{i:04}" for i in range(1, 1001)]
    assert all(e["tx_hex"] == "5354415455530a" for e in samples)
    counts = [sum(e["fault"] in kinds for e in samples) for kinds in (
        (None,), ("PROTOCOL", "SUT_LOGIC"), ("TIMEOUT",), ("INFRA",))]
    stats = data["stress"]
    assert sum(counts) == stats["total"] == 1000
    assert counts == [stats[k] for k in ("ok", "proto_fail", "timeout", "transport_err")]
    for key in ("latency_all_ms", "latency_ok_ms"):
        xs = sorted(e["elapsed_ms"] for e in samples if key == "latency_all_ms" or not e["fault"])
        for field, p in zip(("min", "p50", "p95", "p99", "max"), (0, 50, 95, 99, 100)):
            rank = max(1, (len(xs) * p + 99) // 100)
            assert stats[key][field] == (xs[rank - 1] if xs else None)
        row = stats[key]
        assert row["R_99_50"] == (row["p99"] / row["p50"] if row["p50"] else None)
    if path.parent.name == "timeout_toggle":
        toggles = [i for i, e in enumerate(events) if e["tx_hex"] == "4c454420544f47474c450a"]
        assert len(toggles) == 1
        section = events[toggles[0]:toggles[0] + 4]
        assert [e["action"] for e in section] == ["request", "sync", "flush_input", "probe"]
        assert section[0]["fault"] == "TIMEOUT" and section[-1]["actual"] == "OK LED=ON INTERVAL=2000"
    for name, case in data["cases"].items():
        if case["outcome"] == "skipped":
            continue
        actions = [e for e in events if e["case"] == name]
        for phase in ("setup", "teardown"):
            commands = [e["tx_ascii"] for e in actions if e["phase"] == phase and e["action"] == "request"]
            if path.parent.name == "mixed" and phase == "setup" and name == "test_01_connect":
                assert commands == ["RESET\\n"]
            else:
                assert commands == ["RESET\\n", "STATUS\\n"]
    print(path.parent.as_posix(), len(events), *counts, "quantiles=matched")
    return list(data["cases"])


if __name__ == "__main__":
    orders = set()
    for file in sorted(ROOT.rglob("results.json")):
        order = replay(file)
        if file.parent.name.startswith("shuffle_"):
            orders.add(tuple(order))
    print("distinct shuffled orders", len(orders))
