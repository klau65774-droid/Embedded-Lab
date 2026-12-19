import pytest

from autotest.errors import TransportError
from autotest.protocol import DEFAULT


@pytest.mark.manual_hw
def test_manual_plug(device):
    input("Unplug USB-UART, then press Enter. ")
    try:
        with pytest.raises(TransportError):
            device.request("STATUS", "INFRA")
    finally:
        try:
            device.transport.close()
        except TransportError:
            pass
        input("Reconnect on the same port, then press Enter. ")
        device.transport.open()
    assert device.request("STATUS", DEFAULT) == DEFAULT
