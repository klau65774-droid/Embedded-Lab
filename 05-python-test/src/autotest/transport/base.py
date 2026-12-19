import math
from abc import ABC, abstractmethod
from contextlib import contextmanager

from ..errors import TransportError


@contextmanager
def io_boundary():
    try:
        yield
    except (OSError, ValueError, ImportError) as exc:
        raise TransportError(type(exc).__name__) from None


class BaseTransport(ABC):
    def __init__(self, timeout=0.2):
        if not math.isfinite(timeout) or timeout <= 0:
            raise ValueError("positive finite timeout required")
        self.timeout = timeout

    @abstractmethod
    def open(self): ...

    @abstractmethod
    def close(self): ...

    @abstractmethod
    def write_raw(self, data: bytes): ...

    @abstractmethod
    def read_line(self) -> bytes: ...

    @abstractmethod
    def flush_input(self): ...
