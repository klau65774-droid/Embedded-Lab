"""Run from the project root. The only Python dependency is the standard library."""
import os
from pathlib import Path
import re
import subprocess
import sys


OUT = Path("evidence/sim")
CORE = ["core/modbus_crc.c", "core/reg_map.c", "core/modbus_rtu_slave.c"]
COMMON = ["-std=c17", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-Icore"]
CC = os.getenv("CC", "gcc")


def command(args: list[str], log: Path, *, optional: bool = False) -> int:
    display = "python" if args[0] == sys.executable else (Path(CC).name if args[0] == CC else args[0])
    label = "$ " + " ".join([display, *args[1:]])
    with log.open("a", encoding="utf-8", newline="\n") as stream:
        print(label, file=stream, flush=True)
        result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                timeout=90)
        lines = result.stdout.decode("utf-8", "replace").splitlines()
        for line in lines:
            # Emit only the diagnostic after an installation path in linker output.
            if re.search(r"[A-Za-z]:[\\/]|/(?:Users|home|usr|tmp)/", line):
                line = re.sub(r"^.*?(?:ld(?:\.exe)?|gcc(?:\.exe)?): ", "linker: ", line)
                if re.search(r"[A-Za-z]:[\\/]|/(?:Users|home|usr|tmp)/", line):
                    line = "[local diagnostic path omitted]"
            print(line, file=stream)
            if result.returncode or line.startswith(("POLL ", "requests=", "core checks=", "UNVERIFIED_HW")):
                print(line)
        print(f"exit={result.returncode}", file=stream)
    if result.returncode and not optional:
        print(label, "exit", result.returncode)
        raise SystemExit(result.returncode)
    return result.returncode


def matrix(name: str, flags: list[str]) -> None:
    print(f"[{name}]", " ".join(flags))
    log = OUT / f"{name}.log"
    log.write_text("PC simulation | fixed sensor values | UNVERIFIED_HW\n", encoding="utf-8")
    command([CC, "-dumpfullversion"], log)
    command([sys.executable, "--version"], log)
    base = [CC, *COMMON, *flags, *CORE]

    def build(target: str, sources: list[str]) -> str:
        dest = "build/" + target + ("" if name == "O0" else "_" + name) + ".exe"
        command([*base, *sources, "-o", dest], log)
        return dest

    command([build("test_core", ["tests/test_core.c"])], log)
    for label, option in (("default", []), ("long", ["-DRS485_T35_US=5000u"]),
                          ("fast", ["-DRS485_BAUD=38400u"])):
        port = build(f"test_port_{label}", ["-Itests/port", "-Istm32", *option,
                                            "tests/port/test_port.c", "stm32/rs485_port.c"])
        command([port], log)

    slave = build("slave_sim", ["sim/slave_sim_main.c"])
    command([sys.executable, "-B", "tools/modbus_master_verify.py", "--mode", "sim",
             "--slave", slave], log)


def main() -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    Path("build").mkdir(exist_ok=True)
    matrix("O0", ["-g", "-O0"])
    matrix("O2", ["-O2"])
    probe = OUT / "ubsan_probe.log"
    probe.write_text("UBSan link probes only\n", encoding="utf-8")
    for mode in ("-fno-sanitize-recover=undefined", "-fsanitize-undefined-trap-on-error"):
        options = ["-g", "-O1", "-fsanitize=undefined", mode]
        if command([CC, *COMMON, *options, *CORE, "tests/test_core.c",
                    "-o", "build/ubsan_probe.exe"], probe, optional=True) == 0:
            matrix("ubsan", options)
            return 0
    print("UBSan unavailable, inspect evidence/sim/ubsan_probe.log")
    return 2


if __name__ == "__main__":
    sys.exit(main())
