class TransportError(Exception):
    """I/O, open or pipe failure."""


class DeviceTimeoutError(Exception):
    def __init__(self, partial=b""):
        super().__init__("missing LF")
        self.partial = partial
        self.recovered = None


class ProtocolError(Exception):
    """Invalid frame."""


class FixtureSetupError(Exception):
    """RESET or default state validation failed."""


def category(exc):
    for kind, label in (
        (TransportError, "INFRA"),
        (DeviceTimeoutError, "TIMEOUT"),
        (ProtocolError, "PROTOCOL"),
        (AssertionError, "SUT_LOGIC"),
        (FixtureSetupError, "FLAKY"),
    ):
        if isinstance(exc, kind):
            return label
    return "HARNESS"
