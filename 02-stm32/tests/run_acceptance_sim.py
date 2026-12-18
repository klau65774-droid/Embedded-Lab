"""Rebuild each gate and preserve merged raw stdout/stderr for every process."""
import argparse
from pathlib import Path
import subprocess

FLAGS = "-std=c17 -Wall -Wextra -Wpedantic -Werror".split()
LOG = Path("evidence/sim")


def run(args: list[str], name: str) -> None:
    print("$", *args, flush=True)
    with (LOG / name).open("wb") as stream:
        result = subprocess.run(args, stdout=stream, stderr=subprocess.STDOUT, timeout=60)
    print("exit", result.returncode, name, flush=True)
    if result.returncode or (args[0] == "gcc" and (LOG / name).stat().st_size):
        raise SystemExit(result.returncode or 1)


def verify_sim(lines: list[str]) -> None:
    samples = [line for line in lines if line.startswith("tick=")]
    keys = [line for line in lines if line.startswith("KEY ")]
    if len(samples) != 3598 or len(keys) != 26 or not lines[-1].startswith("PASS "):
        raise SystemExit("incomplete simulation")
    for i, line in enumerate(samples, 1):
        fields = dict(item.split("=") for item in line.split())
        gap = 0 if i == 1 else 3000 if 1801 <= i <= 1804 else 2007 if i == 2698 else 2000
        if (int(fields["samples"]) != i or int(fields["gap_ms"]) != gap
                or int(fields["err_ms"]) != (7 if i == 2698 else 0)):
            raise SystemExit(f"sample timing or sequence error at {i}")
        if (fields["temp"] == "--.-") != (8 <= i <= 11 or 3590 <= i <= 3593):
            raise SystemExit(f"stale or missing temperature at {i}")
        if (fields["STATE"] == "FAULT") != (10 <= i <= 11 or 3592 <= i <= 3593):
            raise SystemExit(f"fault mismatch at {i}")
    events = [s for s in lines if s.startswith(("CMD ", "POT ", "regions "))]
    if len(events) != 8:
        raise SystemExit("missing dynamic events")
    print(*events, sep="\n")
    print("verified 3598 samples and 26 key events")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--stage", type=int, choices=[1, 2, 3], default=3)
    stage = parser.parse_args().stage
    LOG.mkdir(parents=True, exist_ok=True)
    Path("build").mkdir(exist_ok=True)
    core = [p.as_posix() for p in sorted(Path("core").glob("*.c"))]
    targets = {
        "unit": ["-DP02_FORMAT_PROBE", "tests/unit.c"],
        "sim": ["sim/sim_main.c"],
        "hal": ["-Istm32", "-Itests/hal_stub", "-DP02_PROBE", "stm32/display.c",
                "tests/hal_stub/test_board.c"],
    }
    results: list[str] = []
    for suffix, opt in [("", ["-g", "-O0"]), (".O2", ["-O2"])]:
        for name, sources in list(targets.items())[:stage]:
            target = name + suffix
            exe = f"build/{target}.exe"
            # Probes include the unmodified production .c once for private-state tests.
            modules = [p for p in core if name != "unit" or p != "core/oled_view.c"]
            run(["gcc", *FLAGS, *opt, "-Icore", *modules, *sources, "-o", exe],
                f"{target}.build.log")
            run([exe], f"{target}.log")
            if name == "sim":
                lines = (LOG / f"{target}.log").read_text(encoding="utf-8").splitlines()
                verify_sim(lines)
                summary = lines[-4:]
            if name == "hal":
                checks = (LOG / f"{target}.log").read_text(encoding="utf-8").splitlines()
                if sum(s.startswith("cut=") for s in checks) != 83 or not checks[-1].startswith("PASS "):
                    raise SystemExit("incomplete HAL test")
                if not any("dropped=0 replies=9 correct=9" in s for s in checks):
                    raise SystemExit("missing asynchronous burst evidence")
                details = [s for s in checks if s.startswith("PASS ")]
                print(*summary, *details, sep="\n")
                results.extend([opt[-1], *summary, *details, ""])
    if stage == 3:
        report = Path("docs/ACCEPTANCE_REPORT.md")
        marker = "<!-- PC_RESULTS -->"
        intro = report.read_text(encoding="utf-8").split(marker)[0]
        body = "\n".join(results)
        report.write_text(f"{intro}{marker}\n\n```text\n{body}```\n", encoding="utf-8")


if __name__ == "__main__":
    main()
