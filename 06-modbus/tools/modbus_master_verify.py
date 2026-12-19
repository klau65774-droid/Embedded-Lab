"""Exercise the binary pipe slave. The request length prefix is not part of RTU."""

import argparse
from pathlib import Path
import queue
import struct
import subprocess
import threading
import time
from typing import BinaryIO


REPLY_S = 2.0
SILENCE_S = 0.060
POLL_COUNT = 100


def crc16(data: bytes | bytearray) -> bytes:
    crc = 0xFFFF
    for octet in data:
        crc ^= octet
        for _ in range(8):
            crc = (crc >> 1) ^ (0xA001 if crc & 1 else 0)
    return crc.to_bytes(2, "little")


def adu(body: bytes) -> bytes:
    return body + crc16(body)


def hex_line(data: bytes | bytearray) -> str:
    return data.hex(" ").upper()


def read_pipe(stream: BinaryIO, inbox: queue.Queue[bytes]) -> None:
    # One reader for the lifetime of the process, including all timeout windows.
    try:
        while True:
            chunk = stream.read(512)
            if not chunk:
                break
            inbox.put(chunk)
    finally:
        inbox.put(b"")  # EOF cannot be counted as a silent slave.


class Master:
    def __init__(self, process: subprocess.Popen[bytes]) -> None:
        self.process = process
        self.inbox = queue.Queue()
        self.reader = threading.Thread(target=read_pipe, args=(process.stdout, self.inbox))
        self.reader.start()
        self.requests = self.silent = 0

    def reject_pending(self) -> None:
        try:
            data = self.inbox.get_nowait()
        except queue.Empty:
            return
        if data:
            print("RX hex", hex_line(data))
            raise RuntimeError("unsolicited or late output")
        raise RuntimeError("unexpected EOF")

    def exchange(self, case: str, tx: bytes, expected: bytes | None) -> bytes:
        """Compare the entire wire image. None means no output of any kind."""
        self.reject_pending()
        print(f"[{case}] TX hex {hex_line(tx) or '(empty)'}")
        packet = len(tx).to_bytes(2, "big") + tx
        if self.process.stdin.write(packet) != len(packet):
            raise RuntimeError("short pipe write")
        self.requests += 1
        start = time.perf_counter()
        deadline = start + (SILENCE_S if expected is None else REPLY_S)
        rx = bytearray()
        while expected is None or len(rx) < len(expected):
            try:
                chunk = self.inbox.get(timeout=max(0.0, deadline - time.perf_counter()))
            except queue.Empty:
                elapsed = (time.perf_counter() - start) * 1000
                print(f"[{case}] RX hex {hex_line(rx) or '(none)'} bytes={len(rx)} "
                      f"timeout_ms={elapsed:.3f}")
                if expected is None and not rx and self.process.poll() is None:
                    self.silent += 1
                    return b""
                raise RuntimeError("reply timeout or child exited") from None
            if not chunk:
                print(f"[{case}] RX hex {hex_line(rx) or '(none)'} EOF")
                raise RuntimeError("unexpected EOF")
            rx.extend(chunk)
            if expected is None:
                break
        print(f"[{case}] RX hex {hex_line(rx)}")
        if expected is None:
            raise RuntimeError("response to a silent case")
        if crc16(rx[:-2]) != rx[-2:] or rx != expected:
            raise RuntimeError("expected hex " + hex_line(expected))
        return bytes(rx)

    def finish(self) -> None:
        self.process.stdin.close()
        code = self.process.wait(timeout=REPLY_S)
        self.reader.join(timeout=REPLY_S)
        if self.reader.is_alive():
            raise RuntimeError("pipe did not close")
        extra = self.inbox.get_nowait()
        if extra:
            print("RX hex", hex_line(extra))
            raise RuntimeError("trailing output")
        print(f"requests={self.requests} replies={self.requests - self.silent} "
              f"silent={self.silent} child_exit={code}")
        if code:
            raise RuntimeError("nonzero child exit")


def verify(bus: Master) -> None:
    send = bus.exchange
    read_all = adu(bytes.fromhex("01 03 00 00 00 04"))
    if read_all[-2:] != bytes.fromhex("44 09"):
        raise RuntimeError("master CRC reference mismatch")

    def snapshot(case: str, threshold: int, led: int) -> bytes:
        payload = struct.pack(">hHhH", -55, 625, threshold, led)
        return send(case, read_all, adu(b"\x01\x03\x08" + payload))

    snapshot("initial", 300, 0)
    for qty in (1, 2, 3):
        payload = struct.pack(">hHh", -55, 625, 300)[:2 * qty]
        rx = send(f"read-{qty}", adu(struct.pack(">BBHH", 1, 3, 0, qty)),
                  adu(bytes((1, 3, len(payload))) + payload))
        if qty == 1:
            temperature = int.from_bytes(rx[3:5], "big", signed=True)
            print(f"temperature raw={hex_line(rx[3:5])} signed={temperature} "
                  f"C={temperature / 10:.1f}")
            if temperature != -55:
                raise RuntimeError("signed temperature mismatch")

    for case, body, threshold, led in (
        ("threshold-min", "01 06 00 02 FF 38", -200, 0),
        ("threshold-max", "01 06 00 02 03 20", 800, 0),
        ("led-on", "01 06 00 03 00 01", 800, 1),
        ("batch", "01 10 00 02 00 02 04 FF 9C 00 00", -100, 0),
        ("batch-threshold", "01 10 00 02 00 01 02 01 5E", 350, 0),
        ("batch-led", "01 10 00 03 00 01 02 00 01", 350, 1),
    ):
        request = bytes.fromhex(body)
        send(case, adu(request), adu(request[:6]))
        snapshot(case + "-readback", threshold, led)

    for case, body, code in (
        ("unsupported-04", "01 04 00 00 00 01", 1),
        ("unsupported-05", "01 05 00 00 FF 00", 1),
        ("read-zero", "01 03 00 00 00 00", 3),
        ("read-five", "01 03 00 00 00 05", 3),
        ("read-span", "01 03 00 03 00 02", 2),
        ("read-wrap", "01 03 FF FF 00 02", 2),
        ("read-short", "01 03", 3),
        ("write-long", "01 06 00 02 00 FA 00", 3),
        ("write-ro0", "01 06 00 00 00 01", 2),
        ("write-ro1", "01 06 00 01 00 01", 2),
        ("write-outside", "01 06 00 04 00 00", 2),
        ("write-low", "01 06 00 02 FF 37", 3),
        ("write-high", "01 06 00 02 03 21", 3),
        ("write-led2", "01 06 00 03 00 02", 3),
        ("atomic-bad-led", "01 10 00 02 00 02 04 00 FA 00 02", 3),
        ("atomic-bad-threshold", "01 10 00 02 00 02 04 03 21 00 00", 3),
        ("batch-ro", "01 10 00 01 00 03 06 00 00 00 FA 00 00", 2),
        ("batch-span", "01 10 00 03 00 02 04 00 00 00 00", 2),
        ("batch-wrap", "01 10 FF FF 00 02 04 00 FA 00 00", 2),
        ("batch-no-count", "01 10 00 02 00 02", 3),
        ("batch-zero", "01 10 00 02 00 00 00", 3),
        ("batch-qty-wrap", "01 10 00 02 80 01 02 00 FA", 3),
        ("batch-count", "01 10 00 02 00 02 02 00 FA", 3),
        ("batch-short", "01 10 00 02 00 02 04 00 FA 00", 3),
        ("batch-long", "01 10 00 02 00 02 04 00 FA 00 00 00", 3),
    ):
        request = bytes.fromhex(body)
        send(case, adu(request), adu(bytes((1, request[1] | 0x80, code))))
        if request[1] in (6, 16):
            snapshot(case + "-unchanged", 350, 1)

    maximum = adu(b"\x01\x04" + bytes(252))
    send("boundary-256", maximum, adu(b"\x01\x84\x01"))
    write = adu(bytes.fromhex("01 06 00 02 01 02"))
    for case, tx in (
        ("bad-crc", write[:-1] + bytes([write[-1] ^ 1])),
        ("wrong-unit", adu(b"\x02" + write[1:-2])),
        ("broadcast", adu(b"\x00" + write[1:-2])),
        ("short-0", b""),
        ("short-1", b"\x01"),
        ("short-2", b"\x01\x03"),
        ("short-3", adu(b"\x01")),
        ("oversize-257", adu(b"\x01\x04" + bytes(253))),
        ("oversize-valid-prefix", maximum + b"\x00"),
    ):
        send(case, tx, None)
        snapshot(case + "-recovery", 350, 1)

    # Model spaced 8N1 characters with an idle bit after each stop. The 8E1
    # receiver samples stop=1 as parity and discards bytes with parity errors.
    damaged = bytes(b for b in write if bin(b).count("1") % 2)
    print("SIM fault 8N1 -> 8E1, parity-error bytes removed, source", hex_line(write))
    send("parity-loss", damaged, None)
    print("Check baud, 8 data bits, even parity, 1 stop bit and UART PE/FE. "
          "Restore 9600 8E1 on both ends.")
    snapshot("parity-recovery", 350, 1)
    send("restored-write", write, write)
    snapshot("restored-read", 258, 1)

    count = 0
    start = time.perf_counter()
    try:
        for index in range(1, POLL_COUNT + 1):
            snapshot(f"poll-{index:03d}", 258, 1)
            count += 1
    finally:
        elapsed = time.perf_counter() - start
        print(f"POLL matched={count}/{POLL_COUNT} rate={count / POLL_COUNT:.2%} "
              f"elapsed_ms={elapsed * 1000:.3f} (pipe incl. logging)")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mode", default="sim", choices=["sim"])
    parser.add_argument("--slave", type=Path, default=Path("build/slave_sim.exe"))
    args = parser.parse_args()
    print("SIM binary pipe, fixed registers [-55, 625, 300, 0], UNVERIFIED_HW")
    print(f"reply_deadline_s={REPLY_S} silence_window_s={SILENCE_S}")
    try:
        with subprocess.Popen([str(args.slave.resolve())], stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, bufsize=0) as process:
            bus = Master(process)
            try:
                verify(bus)
                bus.finish()
            finally:
                if process.poll() is None:
                    process.kill()
                process.wait(timeout=REPLY_S)
                bus.reader.join(timeout=REPLY_S)
    except RuntimeError as error:
        print("ERROR", error)
        return 1
    except (OSError, subprocess.TimeoutExpired) as error:
        print("ERROR slave process", type(error).__name__)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
