import subprocess
import time
from queue import Empty, Queue
from threading import Thread

from ..errors import DeviceTimeoutError, TransportError
from .base import BaseTransport, io_boundary


class PySerialTransport(BaseTransport):
    def __init__(self, port, baud=115200, timeout=0.2):
        super().__init__(timeout)
        self.port, self.baud, self.link = port, baud, None

    def open(self):
        with io_boundary():
            import serial
            self.link = serial.Serial(self.port, self.baud, timeout=self.timeout,
                                      write_timeout=self.timeout)

    def close(self):
        if self.link:
            with io_boundary():
                self.link.close()
        self.link = None

    def _link(self):
        if self.link is None:
            raise TransportError("closed")
        return self.link

    def write_raw(self, data):
        with io_boundary():
            if self._link().write(data) != len(data):
                raise TransportError("short write")

    def read_line(self):
        with io_boundary():
            data = self._link().read_until(b"\n")
        if not data.endswith(b"\n"):
            raise DeviceTimeoutError(data)
        return data

    def flush_input(self):
        with io_boundary():
            self._link().reset_input_buffer()


def _pump(stream, inbox):
    try:
        while chunk := stream.read(1):
            inbox.put(chunk)
    except (ValueError, OSError):
        pass
    finally:
        inbox.put(None)


class SubprocessCliTransport(BaseTransport):
    def __init__(self, cli_bin, timeout=0.2):
        super().__init__(timeout)
        self.binary = cli_bin
        self.process = None

    def open(self):
        self.inbox = Queue()
        with io_boundary():
            self.process = subprocess.Popen(
                [str(self.binary)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                stderr=subprocess.DEVNULL, bufsize=0,
            )
        self.reader = Thread(target=_pump, args=(self.process.stdout, self.inbox),
                             daemon=True)
        self.reader.start()

    def close(self):
        proc, self.process = self.process, None
        if proc is None:
            return
        with io_boundary():
            try:
                proc.stdin.close()
                proc.wait(timeout=self.timeout)
            except (OSError, subprocess.TimeoutExpired):
                proc.kill()
                proc.wait()
            finally:
                proc.stdout.close()
                self.reader.join(self.timeout)

    def _live(self):
        if self.process is None or self.process.poll() is not None:
            raise TransportError("pipe closed")
        return self.process

    def write_raw(self, data):
        with io_boundary():
            if self._live().stdin.write(data) != len(data):
                raise TransportError("short write")

    def read_line(self):
        if self.process is None:
            raise TransportError("closed")
        end = time.perf_counter() + self.timeout
        data = bytearray()
        while (left := end - time.perf_counter()) > 0:
            try:
                byte = self.inbox.get(timeout=left)
            except Empty:
                break
            if byte is None:
                raise TransportError("EOF")
            data.extend(byte)
            if byte == b"\n":
                return bytes(data)
        raise DeviceTimeoutError(bytes(data))

    def flush_input(self):
        self._live()
        while True:
            try:
                if self.inbox.get_nowait() is None:
                    raise TransportError("EOF")
            except Empty:
                return
