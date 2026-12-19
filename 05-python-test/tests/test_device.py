import pytest

from autotest.errors import DeviceTimeoutError
from autotest.protocol import DEFAULT


def expect(client, command, response, **options):
    actual = client.request(command, response, **options)
    assert actual == response


def test_01_connect(device):
    expect(device, "GET LED", "OK LED=OFF")


def test_02_status(device):
    expect(device, "STATUS", DEFAULT)


def test_03_on_loop(device):
    for _ in range(2):
        expect(device, "LED ON", "OK LED=ON")
    expect(device, "GET LED", "OK LED=ON")


def test_04_off_loop(device):
    expect(device, "LED ON", "OK LED=ON")
    for _ in range(2):
        expect(device, "LED OFF", "OK LED=OFF")
    expect(device, "GET LED", "OK LED=OFF")


def test_05_toggle(device):
    for state in ("ON", "OFF"):
        expect(device, "LED TOGGLE", f"OK LED={state}")
        expect(device, "GET LED", f"OK LED={state}")


@pytest.mark.parametrize("value,reply", [
    ("99", "ERR RANGE"), ("100", "OK INTERVAL=100"),
    ("60000", "OK INTERVAL=60000"), ("60001", "ERR RANGE"),
    ("000500", "OK INTERVAL=500"), ("9" * 30, "ERR RANGE"),
    ("-1", "ERR ARG"), ("+100", "ERR ARG"), ("1.5", "ERR ARG"),
    ("123abc", "ERR ARG"), ("0x100", "ERR ARG"),
], ids=["below", "lower", "upper", "above", "zeros", "overflow",
        "minus", "plus", "decimal", "suffix", "hex"])
def test_06_interval(device, value, reply):
    expect(device, f"SET INTERVAL {value}", reply)
    expect(device, "GET INTERVAL", reply if reply.startswith("OK") else "OK INTERVAL=2000")


def test_07_case(device):
    expect(device, "status", "ERR CMD")
    expect(device, "LED on", "ERR ARG")


def test_08_arity(device):
    for cmd in ("LED", "GET LED ON", "SET INTERVAL", "RESET NOW", "STATUS ON"):
        expect(device, cmd, "ERR ARG")


def test_09_silence(device):
    for cmd in (b"\n", b"   \n", b"\r\n"):
        expect(device, cmd, "SILENCE")
    expect(device, "STATUS", DEFAULT)


def test_10_spaces_crlf(device):
    expect(device, b"  GET   LED   \r\n", "OK LED=OFF")


@pytest.mark.parametrize("length", [63, 64])
def test_11_length(device, length):
    cmd = b"STATUS".ljust(length) + b"\r\n"
    expect(device, cmd, DEFAULT if length == 63 else "ERR LONG")
    expect(device, "STATUS", DEFAULT)


@pytest.mark.parametrize("byte", [b"\x00", b"\t", b"\r"], ids=["nul", "tab", "cr"])
def test_12_control(device, byte):
    expect(device, b"LED" + byte + b"ON\n", "ERR CHAR")
    expect(device, "STATUS", DEFAULT)


def test_13_split(device):
    expect(device, b"SET INTERVAL 1234\r\n", "OK INTERVAL=1234", split=15)
    expect(device, "GET INTERVAL", "OK INTERVAL=1234")


def test_14_timeout(device):
    first = len(device.events)
    with pytest.raises(DeviceTimeoutError) as caught:
        device.request("LED TOGGLE", "TIMEOUT")
    assert caught.value.recovered == "OK LED=ON INTERVAL=2000"
    events = device.events[first:]
    assert [e.action for e in events] == ["request", "sync", "flush_input", "probe"]
    assert [bytes.fromhex(e.tx_hex) for e in events] == [b"LED TOGGLE\n", b"\n", b"", b"STATUS\n"]
    assert events[0].fault == "TIMEOUT"


def test_15_reset(device):
    expect(device, "LED ON", "OK LED=ON")
    expect(device, "SET INTERVAL 123", "OK INTERVAL=123")
    for _ in range(2):
        expect(device, "RESET", "OK RESET")
        expect(device, "STATUS", DEFAULT)


def test_16_dirty(device, request):
    expect(device, "LED ON", "OK LED=ON")
    expect(device, "SET INTERVAL 555", "OK INTERVAL=555")
    if getattr(request.config, "dirty_failure", False):
        assert False, "intentional interrupted case"


def test_17_isolation(device):
    expect(device, "STATUS", DEFAULT)


def test_18_error_priority(device):
    expect(device, b"\x00" + b" " * 63 + b"\n", "ERR LONG")
    expect(device, b" " * 64 + b"\n", "ERR LONG")
    expect(device, "STATUS", DEFAULT)
