"""Run on the original tree (red) or the rebuilt tree (green)."""
from pathlib import Path
import subprocess
import sys

red = sys.argv[1:] == ["red"]
name = "p04_fail_repro" if red else "p04_fixed_repro"
out = Path("evidence/sim") / (name + ".log")
if not red:
    i = 1
    while out.exists():
        i += 1
        out = out.with_name(f"{name}_{i}.log")
with out.open("xb") as log:
    def emit(s):
        log.write(s.encode())
        print(s, end="", flush=True)

    def run(cmd):
        emit("$ " + " ".join(cmd) + "\n")
        p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
        log.write(p.stdout)
        sys.stdout.buffer.write(p.stdout)
        emit(f"exit={p.returncode}\n")
        return p.returncode

    flags = "-std=c17 -Wall -Wextra -Wpedantic -Werror -Icore -Isim -Istm32_freertos -pthread".split()
    if sys.platform == "win32":
        flags.append("-static")
    failed = False
    for san in ([], ["-fsanitize=undefined", "-fsanitize-trap=undefined"]):
        for opt in (["-g", "-O0"], ["-O2"]):
            exe = "build/round1_probe.exe"
            if run(["gcc", *flags, *opt, *san, "tests/round1_probe.c", "core/monitor.c",
                    "stm32_freertos/iwdg.c", "-o", exe]):
                sys.exit(2)
            failed |= bool(run([exe]))
    for exe in sorted(Path("build").glob("monitor_*.exe")):
        data = subprocess.check_output(["objdump", "-p", exe]).decode(errors="replace")
        dlls = [line.split()[-1] for line in data.splitlines() if "DLL Name:" in line]
        external = [s for s in dlls if s.lower().startswith(("libwinpthread", "libgcc", "libstdc++"))]
        emit(f"$ objdump -p {exe.as_posix()} [DLL imports]\n" + " ".join(dlls) + "\n")
        failed |= bool(external) or not dlls
    emit("RESULT=" + ("FAIL" if failed else "PASS") + "\n")
    sys.exit(int(failed))
