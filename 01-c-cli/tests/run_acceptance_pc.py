"""Run from any directory after building cli.exe. No shell/text conversion."""
from pathlib import Path
import json
import subprocess
from datetime import datetime

ROOT = Path(__file__).resolve().parents[1]
SIM = ROOT / "evidence" / "sim"
DEFAULT = b"OK LED=OFF INTERVAL=2000\n"
ON = b"OK LED=ON\n"
OFF = b"OK LED=OFF\n"
SET = b"SET INTERVAL "
Case = tuple[bytes, bytes]


def settings(values: list[bytes]) -> bytes:
    return b"".join(SET + value + b"\n" for value in values)


def cases() -> dict[str, list[Case]]:
    long_line = b"STATUS" + b" " * 57
    mixed = b"".join(b"LED " + bytes([x]) + b"ON\n" for x in (0, 9, 13))
    toggled = b"".join((ON if i % 2 == 0 else OFF) * 2 for i in range(50))
    return {
        "T01": [(b"HELP\nVERSION\nSTATUS\n",
                 b"OK HELP VERSION STATUS LED GET SET RESET\nOK VERSION 1.0.0\n" + DEFAULT)],
        "T02": [(b"LED ON\nLED ON\nGET LED\nLED OFF\nLED OFF\n", ON * 3 + OFF * 2)],
        "T03": [(b"LED TOGGLE\nLED TOGGLE\nSTATUS\n", ON + OFF + DEFAULT)],
        "T04": [(settings([b"100", b"60000", b"000500"]) + b"GET INTERVAL\n",
                 b"OK INTERVAL=100\nOK INTERVAL=60000\n" + b"OK INTERVAL=500\n" * 2),
                (b"LED ON\n" + SET + b"0" * 47 + b"500\nSTATUS\nRESET\nGET INTERVAL\nSTATUS\n",
                 ON + b"OK INTERVAL=500\nOK LED=ON INTERVAL=500\nOK RESET\nOK INTERVAL=2000\n" + DEFAULT)],
        "T05": [(settings([b"99", b"60001", b"9" * 30]) + b"GET INTERVAL\n",
                 b"ERR RANGE\n" * 3 + b"OK INTERVAL=2000\n"),
                (settings([b"0", b"4294967796", b"18446744073709552116"]) + b"STATUS\n",
                 b"ERR RANGE\n" * 3 + DEFAULT)],
        "T06": [(settings([b"-1", b"+100", b"1.5", b"123abc", b"0x100"]) + b"STATUS\n",
                 b"ERR ARG\n" * 5 + DEFAULT),
                (b"LED ON\nSET INTERVAL 500\nSET INTERVAL 9999999999999abc\nSTATUS\n",
                 ON + b"OK INTERVAL=500\nERR ARG\nOK LED=ON INTERVAL=500\n")],
        "T07": [(b"led on\nLED\nLED BAD\nSTATUS X\nSET INTERVAL\n",
                 b"ERR CMD\n" + b"ERR ARG\n" * 4),
                (b"GET TEMP\nLED ON X\nSET INTERVAL 500 X\nRESET X\nEXIT X\nSTATUS\n",
                 b"ERR ARG\n" * 5 + DEFAULT)],
        "T08": [(b"\n\r\n   \n   LED   ON   \r\n", ON)],
        "T09": [(long_line + b"\n" + long_line + b" \nSTATUS\n",
                 DEFAULT + b"ERR LONG\n" + DEFAULT),
                (long_line + b"\r\n" + b" " * 63 + b"\r\n" + b" " * 64 + b"\n"
                 + b"\0" + b"x" * 63 + b"\r\n" + b"LED ON" + b"x" * 4096 + b"\nSTATUS\n",
                 DEFAULT + b"ERR LONG\n" * 3 + DEFAULT),
                (b"X" * 63 + b"\rA\n", b"ERR LONG\n"),
                (b"X" * 4 + b"\t" + b"X" * 65 + b"\n", b"ERR LONG\n")],
        "T10": [(mixed + b"GET LED\n", b"ERR CHAR\n" * 3 + OFF),
                (b"LED ON\x1a\n\x7f\n\x80\n\xff\n\r\r\nLED ON\0\t\rX\nSTATUS\n",
                 b"ERR CHAR\n" * 6 + DEFAULT)],
        "T11": [(b"EXIT\n", b"OK BYE\n"), (b"LED ON", b""),
                (b"EXIT\nSTATUS\n", b"OK BYE\n"), (b"\0" * 256 + b"\r", b"")],
        "T12": [(b"LED TOGGLE\nGET LED\n" * 50, toggled)],
    }


def main() -> int:
    SIM.mkdir(parents=True, exist_ok=True)
    stamp = datetime.now().astimezone().isoformat(timespec="seconds")
    rows: list[dict[str, object]] = []
    report = ["# P01 PC acceptance", "", stamp, "",
              "|Case|Run|Exit|Lines|Result|", "|---|---:|---:|---:|---|"]
    detail: list[str] = []
    passed = 0
    suite = cases()
    for name, runs in suite.items():
        success = True
        for index, (payload, expected) in enumerate(runs, 1):
            proc = subprocess.run([str(ROOT / "cli.exe")], input=payload,
                                  capture_output=True, timeout=10, check=False)
            ok = proc.returncode == 0 and proc.stdout == expected and proc.stderr == b""
            success = success and ok
            result = "PASS" if ok else "FAIL"
            lines = proc.stdout.count(b"\n")
            rows.append(dict(case=name, run=index, input_hex=payload.hex(),
                             expected_hex=expected.hex(), stdout_hex=proc.stdout.hex(),
                             stderr_hex=proc.stderr.hex(), exit_code=proc.returncode,
                             lines=lines, result=result))
            report.append(f"|{name}|{index}|{proc.returncode}|{lines}|{result}|")
            detail.extend(["", f"## {name} / {index}", "", "~~~text",
                           f"input    {payload!r}", f"expected {expected!r}",
                           f"actual   {proc.stdout!r}", f"stderr   {proc.stderr!r}", "~~~"])
            print(f"{name}.{index} {result} exit={proc.returncode} lines={lines}")
        passed += int(success)
    summary = f"{passed}/{len(suite)} PASS, {len(rows)} processes"
    print(summary)
    data = dict(timestamp=stamp, passed=passed, total=len(suite), runs=rows)
    (SIM / "acceptance.json").write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    (SIM / "acceptance.md").write_text("\n".join(report + ["", summary] + detail) + "\n",
                                       encoding="utf-8")
    return int(passed != len(suite))


if __name__ == "__main__":
    raise SystemExit(main())
