"""Use the same isolated probes against either revision. Keep first evidence immutable."""
from pathlib import Path
import os
import sys
from run_acceptance_sim import execute


def main() -> int:
    os.chdir(Path(__file__).resolve().parents[1])
    Path("build").mkdir(exist_ok=True)
    cmd = ("gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -g -O0 "
           "-Idrivers -Isim -Istorage -Istm32 -Itests/hal_stub "
           "drivers/hal_bus.c drivers/bme280.c drivers/w25qxx.c storage/datalog.c "
           "sim/mock_bme280.c sim/mock_w25q.c stm32/hal_bus_port.c "
           "stm32/app_datalogger.c tests/p03_repro.c -o build/p03_repro.exe")
    folder = Path("evidence/sim")
    folder.mkdir(parents=True, exist_ok=True)
    stem = "p03_fail_repro" if sys.argv[1:] == ["--baseline"] else "p03_fixed_repro"
    path = folder / (stem + ".log")
    index = 1
    while path.exists():
        index += 1
        path = folder / f"{stem}_{index}.log"
    print(path.as_posix(), flush=True)
    with path.open("xb") as log:
        return (execute(["gcc", "-dumpfullversion"], log) or execute(cmd.split(), log)
                or execute(["build/p03_repro.exe"], log))


if __name__ == "__main__":
    sys.exit(main())
