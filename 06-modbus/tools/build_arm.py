"""Link the UNVERIFIED_HW example using local Arm Compiler 6 and STM32CubeF4."""
import os
from pathlib import Path
import subprocess
import sys


def main() -> int:
    if not os.getenv("STM32CUBE_F4"):
        print("Set STM32CUBE_F4 to the local firmware package root.")
        return 2
    cube = Path(os.environ["STM32CUBE_F4"]).resolve()
    out = Path("build/arm")
    out.mkdir(parents=True, exist_ok=True)
    log = Path("evidence/sim/arm.log")
    log.parent.mkdir(parents=True, exist_ok=True)
    template = "Projects/STM32F4-Discovery/Templates"
    hal = "Drivers/STM32F4xx_HAL_Driver"
    includes = [f"{template}/Inc", f"{hal}/Inc", "Drivers/CMSIS/Device/ST/STM32F4xx/Include",
                "Drivers/CMSIS/Include"]
    with log.open("w", encoding="utf-8", newline="\n") as evidence:
        def record(line: str) -> None:
            print(line, file=evidence, flush=True)
            print(line)

        def run(tool: str, args: list[str]) -> None:
            name = str(Path(os.getenv("ARM_BIN", "")) / tool)
            record("$ " + " ".join([tool, *args]))
            command = [name, *(arg.replace("$CUBE", cube.as_posix()) for arg in args)]
            result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    timeout=90)
            output = result.stdout.decode("utf-8", "replace").replace("\\", "/")
            for root, alias in ((cube, "$CUBE"), (Path.cwd(), ".")):
                output = output.replace(root.as_posix(), alias)
            if output.strip():
                # Do not write host installation paths from compiler diagnostics.
                for line in output.splitlines():
                    record("[local path omitted]" if ":/" in line else line)
            record(f"exit={result.returncode}")
            if result.returncode:
                raise SystemExit(result.returncode)

        record("UNVERIFIED_HW | Cortex-M4 | $CUBE = STM32CUBE_F4")
        run("armclang", ["--version"])
        target = ["--target=arm-arm-none-eabi", "-mcpu=cortex-m4", "-mthumb",
                  "-mfpu=fpv4-sp-d16", "-mfloat-abi=hard", "-std=c17", "-O2",
                  "-ffunction-sections", "-fdata-sections", "-DSTM32F407xx", "-DUSE_HAL_DRIVER",
                  "-Icore", "-Istm32", *(f"-isystem$CUBE/{p}" for p in includes)]
        sources = ["core/modbus_crc.c", "core/reg_map.c", "core/modbus_rtu_slave.c",
                   "stm32/rs485_port.c", "stm32/main.c", f"$CUBE/{template}/Src/system_stm32f4xx.c"]
        for module in ("", "_cortex", "_rcc", "_gpio", "_uart", "_dma"):
            sources.append(f"$CUBE/{hal}/Src/stm32f4xx_hal{module}.c")
        objects = []
        for source in sources:
            obj = f"{out.as_posix()}/{Path(source).stem}.o"
            flags = [] if source.startswith("$CUBE") else ["-Wall", "-Wextra", "-Wpedantic", "-Werror"]
            run("armclang", [*target, *flags, "-c", source, "-o", obj])
            objects.append(obj)
        run("armasm", ["--cpu=Cortex-M4.fp", "--apcs=/hardfp",
                       f"$CUBE/{template}/MDK-ARM/startup_stm32f407xx.s", "-o", "build/arm/startup.o"])
        run("armlink", ["--cpu=Cortex-M4.fp", "--entry=Reset_Handler", "--scatter=stm32/f407.sct",
                        "--info=totals", "--map", "--symbols", "--list=build/arm/p06.map",
                        "build/arm/startup.o", *objects, "-o", "build/arm/p06.axf"])
        run("fromelf", ["--bin", "--output=build/arm/p06.bin", "build/arm/p06.axf"])
        image = (out / "p06.bin").read_bytes()
        record(f"image_bytes={len(image)}")
        for name, slot in (("SP", 0), ("Reset", 1), ("SysTick", 15), ("TIM2", 16 + 28),
                           ("USART2", 16 + 38)):
            value = int.from_bytes(image[4 * slot:4 * slot + 4], "little")
            record(f"vector {name} 0x{value:08X}")
            if slot == 0:
                valid = 0x20000000 < value <= 0x20020000 and value % 8 == 0
            else:
                valid = 0x08000000 <= value < 0x08000000 + len(image) and value % 2 == 1
            if not valid:
                return 1
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, subprocess.TimeoutExpired) as error:
        print("Local Arm build error", type(error).__name__)
        sys.exit(2)
