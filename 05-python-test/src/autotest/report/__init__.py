import json
from dataclasses import asdict
from pathlib import Path


def render(result):
    summary = result["pytest"]
    lines = [
        f'target_mode: {result["target_mode"]}  ',
        f'Mode: {result["target_mode"]}  ',
        f'backend: {result["backend"]}  ',
        f'{result["hardware_status"]}',
        "",
        "# P05 / P01",
        "",
        f'pytest · passed {summary["passed"]} / failed {summary["failed"]} / '
        f'skipped {summary["skipped"]} · exit {summary["exit_code"]}',
        "",
        f'人工拔插 manual_hw · {result["manual_hw"]}',
        "",
        f'运行故障 · {result["run_fault"] or "—"}',
        "",
        "| pytest | outcome | phase / fault |",
        "|---|---|---|",
    ]
    for name, case in result["cases"].items():
        faults = ", ".join(f'{f["phase"]} / {f["category"]}' for f in case["faults"])
        lines.append(f'| {name} | {case["outcome"]} | {faults} |')
    s = result["stress"]
    if s:
        lines += [
            "", "## STATUS × 1000", "",
            f'total {s["total"]} = ok {s["ok"]} + proto_fail {s["proto_fail"]} + '
            f'timeout {s["timeout"]} + transport_err {s["transport_err"]}',
            "",
            f'失败率 {s["failure_rate"]:.2%}（含超时），超时率 {s["timeout_rate"]:.2%}。',
            "", s["percentile_method"], "",
            "| ms | Min | P50 | P95 | P99 | Max | R99/50 |",
            "|---|---:|---:|---:|---:|---:|---:|",
        ]
        for key in ("latency_ok_ms", "latency_all_ms"):
            row = s[key]
            values = [row[k] for k in ("min", "p50", "p95", "p99", "max", "R_99_50")]
            cells = ["—" if v is None else f"{v:.6f}" for v in values]
            lines.append(f'| {key} | ' + " | ".join(cells) + " |")
    else:
        lines += ["", "未执行压测。"]
    return "\n".join(lines) + "\n"


def save(folder: Path, result, events):
    folder.mkdir(parents=True, exist_ok=True)
    with (folder / "trace.jsonl").open("w", encoding="utf-8") as stream:
        for seq, entry in enumerate(events, 1):
            event = dict(seq=seq, target_mode=result["target_mode"], **asdict(entry))
            stream.write(json.dumps(event, ensure_ascii=False) + "\n")
    (folder / "results.json").write_text(
        json.dumps(result, ensure_ascii=False, indent=2, allow_nan=False) + "\n",
        encoding="utf-8",
    )
    (folder / "report.md").write_text(render(result), encoding="utf-8")
