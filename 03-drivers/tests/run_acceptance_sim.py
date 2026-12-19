"""Build and run the requested milestone from the project root."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
from typing import BinaryIO


def execute(command: list[str], log: BinaryIO) -> int:
    def emit(data: bytes) -> None:
        log.write(data)
        log.flush()
        sys.stdout.buffer.write(data)
        sys.stdout.buffer.flush()

    emit(("$ " + " ".join(command) + "\n").encode())
    try:
        run = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             timeout=60, check=False)
        emit(run.stdout)
        code = run.returncode
    except subprocess.TimeoutExpired as exc:
        emit((exc.stdout or b"") + b"timeout\n")
        code = 124
    except OSError as exc:
        emit(f"launch error errno={exc.errno}\n".encode())
        code = 127
    emit(f"exit={code}\n".encode())
    return code


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--stage", type=int, choices=(1, 2, 3), default=3)
    parser.add_argument("--ubsan", action="store_true", help="GCC undefined behavior traps")
    args = parser.parse_args()
    stage = args.stage
    os.chdir(Path(__file__).resolve().parents[1])
    Path("build").mkdir(exist_ok=True)
    folder = Path("evidence/sim")
    folder.mkdir(parents=True, exist_ok=True)
    sources = ["drivers/hal_bus.c", "drivers/bme280.c", "drivers/w25qxx.c",
               "sim/mock_bme280.c", "sim/mock_w25q.c", "tests/test_datalogger.c"]
    flags = ["-std=c17", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
             f"-DSTAGE={stage}", "-Idrivers", "-Isim"]
    if stage >= 2:
        sources.append("storage/datalog.c")
        flags.append("-Istorage")
    if stage >= 3:
        sources.extend(["stm32/hal_bus_port.c", "stm32/app_datalogger.c",
                        "tests/hal_stub/hal_stub.c"])
        flags.extend(["-Istm32", "-Itests/hal_stub"])
    if args.ubsan:
        flags.extend(["-fsanitize=undefined", "-fsanitize-trap=undefined"])
    for opt in (["-g", "-O0"], ["-O2"]):
        stem = f"M{stage}_{opt[-1][1:]}"
        if args.ubsan:
            stem += "_ubsan"
        binary = f"build/{stem}.exe"
        path = folder / f"{stem}.log"
        attempt = 1
        while path.exists():
            attempt += 1
            path = folder / f"{stem}_{attempt}.log"
        print(path.as_posix(), flush=True)
        with path.open("xb") as log:
            for cmd in (["gcc", "-dumpfullversion"],
                        ["gcc", *flags, *opt, *sources, "-o", binary], [binary]):
                code = execute(cmd, log)
                if code:
                    return code
    return 0


if __name__ == "__main__":
    sys.exit(main())
