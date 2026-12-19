import time
from collections import deque
from threading import Event

from ..errors import DeviceTimeoutError, TransportError
from .base import BaseTransport


class VirtualDeviceTransport(BaseTransport):
    """Synchronous P01 model. Delay applies to delivery, never to execution."""

    def __init__(self, timeout=0.2, bug=None, timeout_on=None, delay_ms=0):
        super().__init__(timeout)
        self.bug, self.timeout_on = bug, timeout_on
        self.delay = delay_ms / 1000
        self.online = False

    def open(self):
        self.online = True
        self.pending = b""
        self.out = deque()
        self.led, self.interval = "OFF", 2000

    def close(self):
        self.online = False

    def _check(self):
        if not self.online:
            raise TransportError("closed")

    def flush_input(self):
        self._check()
        self.out.clear()

    def write_raw(self, data):
        self._check()
        *lines, self.pending = (self.pending + data).split(b"\n")
        for line in lines:
            response = self._execute(line.removesuffix(b"\r"))
            if response:
                self.out.append((time.perf_counter() + self.delay,
                                 (response + "\n").encode("ascii")))

    def read_line(self):
        self._check()
        now = time.perf_counter()
        if not self.out or self.out[0][0] > now + self.timeout:
            Event().wait(self.timeout)
            raise DeviceTimeoutError()
        due, frame = self.out.popleft()
        if due > now:
            Event().wait(due - now)
        return frame

    def _execute(self, body):
        if len(body) > 63:
            return "ERR LONG"
        if any(x < 32 or x > 126 for x in body):
            return "ERR CHAR"
        words = body.decode("ascii").split()
        match words:
            case []:
                return None
            case ["RESET"]:
                self.led, self.interval = "OFF", 2000
                return "OK RESET"
            case ["STATUS"]:
                return f"OK LED={self.led} INTERVAL={self.interval}"
            case ["LED", ("ON" | "OFF") as state]:
                self.led = state
            case ["LED", "TOGGLE"]:
                self.led = "OFF" if self.led == "ON" else "ON"
                if self.timeout_on == "TOGGLE":
                    return None
            case ["GET", "LED"]:
                pass
            case ["GET", "INTERVAL"]:
                return f"OK INTERVAL={self.interval}"
            case ["SET", "INTERVAL", value]:
                if not value.isdecimal():
                    return "ERR ARG"
                n = int(value)
                if not 100 <= n <= 60000 or (self.bug == "range_upper" and n == 60000):
                    return "ERR RANGE"
                self.interval = n
                return f"OK INTERVAL={n}"
            case ["LED" | "SET" | "GET" | "RESET" | "STATUS", *_]:
                return "ERR ARG"
            case _:
                return "ERR CMD"
        return f"OK LED={self.led}"
