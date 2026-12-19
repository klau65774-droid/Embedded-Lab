import re
import time
from dataclasses import dataclass
from datetime import datetime, timezone

from ..errors import DeviceTimeoutError, ProtocolError, TransportError, category
from ..transport import BaseTransport

DEFAULT = "OK LED=OFF INTERVAL=2000"
STATUS = r"OK LED=(?:ON|OFF) INTERVAL=(?:0|[1-9][0-9]*)"
FRAME = re.compile(
    rf"{STATUS}|OK LED=(?:ON|OFF)|OK INTERVAL=(?:0|[1-9][0-9]*)|OK RESET"
    r"|ERR (?:ARG|CMD|LONG|CHAR|RANGE|RX_OVERFLOW)"
)


def command_class(data):
    cmd = b" ".join(data.split())
    if cmd in (b"STATUS", b"GET LED", b"GET INTERVAL"):
        return "Safe"
    if cmd == b"LED TOGGLE":
        return "Non-idempotent"
    if cmd in (b"LED ON", b"LED OFF", b"RESET") or re.fullmatch(rb"SET INTERVAL [0-9]+", cmd):
        return "Idempotent"
    return "Raw"


def escaped(data):
    return repr(data)[2:-1]


def parse(frame):
    if not frame.endswith(b"\n"):
        raise ProtocolError("missing LF")
    try:
        body = frame[:-1].decode("ascii")
    except UnicodeDecodeError:
        raise ProtocolError("non-ASCII") from None
    if not FRAME.fullmatch(body):
        raise ProtocolError("invalid reply")
    return body


@dataclass
class Interaction:
    case: str
    phase: str
    action: str
    timestamp: str
    command_class: str
    expected: str
    tx_hex: str = ""
    tx_ascii: str = ""
    rx_hex: str = ""
    rx_ascii: str = ""
    actual: str = ""
    fault: str | None = None
    elapsed_ms: float = 0.0


class DeviceClient:
    def __init__(self, transport: BaseTransport):
        self.transport = transport
        self.events = []
        self.case, self.phase = "session", "open"

    def _exchange(self, data, expected, action="request", kind=None):
        event = Interaction(self.case, self.phase, action,
                            datetime.now(timezone.utc).isoformat(),
                            kind or command_class(data), expected,
                            data.hex(), escaped(data))
        self.events.append(event)
        rx = b""
        start = time.perf_counter()
        try:
            if action == "flush_input":
                self.transport.flush_input()
            else:
                self.transport.write_raw(data)
                if action in ("request", "probe"):
                    try:
                        rx = self.transport.read_line()
                    except DeviceTimeoutError as exc:
                        rx = exc.partial
                        if expected != "SILENCE" or rx:
                            raise
                        event.actual = "SILENCE"
                        return event.actual
                    event.actual = parse(rx)
                    if action == "probe" and not re.fullmatch(STATUS, event.actual):
                        raise ProtocolError("not a state reply")
            return event.actual
        except (TransportError, ProtocolError, DeviceTimeoutError) as exc:
            event.fault = category(exc)
            event.actual = event.actual or escaped(rx)
            raise
        finally:
            event.elapsed_ms = round((time.perf_counter() - start) * 1000, 6)
            event.rx_hex, event.rx_ascii = rx.hex(), escaped(rx)

    def request(self, cmd, expected, *, split=None):
        data = cmd.encode("ascii") + b"\n" if isinstance(cmd, str) else cmd
        kind = command_class(data)
        if split is not None:
            self._exchange(data[:split], "fragment", "fragment", kind)
            data = data[split:]
        try:
            return self._exchange(data, expected, kind=kind)
        except DeviceTimeoutError as exc:
            try:
                exc.recovered = self.recover_after_timeout(cmd)
            except (DeviceTimeoutError, TransportError, ProtocolError) as recovery:
                raise exc from recovery
            raise

    def recover_after_timeout(self, last_cmd):
        # Only probe. The lost response does not reveal whether last_cmd ran.
        self._exchange(b"\n", "sync", "sync")
        self._exchange(b"", "discard buffered input", "flush_input")
        return self._exchange(b"STATUS\n", STATUS, "probe")
