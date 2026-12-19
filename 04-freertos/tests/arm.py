"""Compile firmware objects against the installed CubeF4 SDK, without host stubs."""
import os
from pathlib import Path
import subprocess
import re

root = Path(os.environ["CUBE_F4"]).resolve()
rtos = "Middlewares/Third_Party/FreeRTOS/Source"
cmsis = "Drivers/CMSIS"
incs = [rtos + "/include", rtos + "/portable/GCC/ARM_CM4F",
        cmsis + "/Include", cmsis + "/Device/ST/STM32F4xx/Include"]
flags = ["--target=arm-arm-none-eabi", "-mcpu=cortex-m4", "-mfpu=fpv4-sp-d16",
         "-mfloat-abi=hard", "-std=c17", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
         "-O2", "-DSTM32F407xx", "-Icore", "-Istm32_freertos"]
for inc in incs:
    flags.extend(["-isystem", str(root / inc)])
Path("build").mkdir(exist_ok=True)
i = 1
path = Path("evidence/sim/ARM_1.log")
while path.exists():
    i += 1
    path = path.with_name(f"ARM_{i}.log")
with path.open("x", encoding="utf8") as log:
    def run(args):
        cmd = ["armclang", *args]
        p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        out = "$ " + " ".join(cmd) + "\n" + p.stdout.decode(errors="replace")
        out = out.replace(str(root), "$CUBE_F4").replace(root.as_posix(), "$CUBE_F4")
        out = re.sub(r"[A-Za-z]:[\\/][^\n]*", "[local path omitted]", out)
        print(out, "exit=", p.returncode)
        log.write(out + f"exit={p.returncode}\n")
        if p.returncode:
            raise SystemExit(1)

    log.write("[BUILD] ARM objects only, SDK prefix mapped to $CUBE_F4; UNVERIFIED_HW\n")
    run(["--version"])
    for src in ("core/monitor.c", "stm32_freertos/tasks.c", "stm32_freertos/iwdg.c"):
        run([*flags, "-c", src, "-o", "build/" + Path(src).stem + ".o"])
