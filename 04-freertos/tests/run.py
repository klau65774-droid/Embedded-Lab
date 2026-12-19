"""Run from project root. Preserve each attempt, including failed runs."""
from pathlib import Path
import subprocess
import sys

stage = int(sys.argv[1]) if len(sys.argv) == 2 else 3
assert stage in (1, 2, 3)
Path("build").mkdir(exist_ok=True)
Path("evidence/sim").mkdir(parents=True, exist_ok=True)
flags = "-std=c17 -Wall -Wextra -Wpedantic -Werror -Icore".split()
targets = {"core": ["core/monitor.c", "tests/core_test.c"]}
if stage >= 2:
    targets["monitor"] = ["-Isim", "-Istm32_freertos", "-pthread", f"-DSTAGE={stage}",
                          "core/monitor.c", "stm32_freertos/tasks.c",
                          "stm32_freertos/iwdg.c", "sim/kernel.c", "tests/system_test.c"]
    if sys.platform == "win32":
        targets["monitor"].append("-static")
for san in ([], ["-fsanitize=undefined", "-fsanitize-trap=undefined"]):
    for opt in (["-g", "-O0"], ["-O2"]):
        stem = f"M{stage}_{opt[-1][1:]}" + ("_ubsan" if san else "")
        path = Path(f"evidence/sim/{stem}.log")
        i = 1
        while path.exists():
            i += 1
            path = Path(f"evidence/sim/{stem}_{i}.log")
        print(path, flush=True)
        with path.open("xb") as stream:
            def run(cmd):
                stream.write(("$ " + " ".join(cmd) + "\n").encode())
                stream.flush()
                p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                   timeout=60)
                stream.write(p.stdout)
                stream.write(f"exit={p.returncode}\n".encode())
                if p.returncode:
                    sys.stdout.buffer.write(p.stdout)
                    sys.exit(1)

            run(["gcc", "-dumpfullversion"])
            for key, files in targets.items():
                binary = f"build/{key}_{stem}.exe"
                run(["gcc", *flags, *opt, *san, *files, "-o", binary])
                run([binary])
                if key == "monitor" and stage >= 3:
                    for scenario in ("steady", "load", "locks", "0", "1", "2", "3"):
                        run([binary, scenario])
