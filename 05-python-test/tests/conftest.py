import pytest

from autotest.errors import DeviceTimeoutError, FixtureSetupError, ProtocolError, TransportError
from autotest.protocol import DEFAULT, DeviceClient
from autotest.transport import VirtualDeviceTransport


@pytest.fixture(scope="session")
def connection(pytestconfig):
    if hasattr(pytestconfig, "p05"):
        yield pytestconfig.p05.client
        return
    transport = VirtualDeviceTransport()
    transport.open()
    try:
        yield DeviceClient(transport)
    finally:
        transport.close()


def reset(client, phase):
    client.phase = phase
    try:
        for command, expected in (("RESET", "OK RESET"), ("STATUS", DEFAULT)):
            if client.request(command, expected) != expected:
                client.events[-1].fault = "FLAKY"
                raise FixtureSetupError(phase)
    except (TransportError, DeviceTimeoutError, ProtocolError) as exc:
        raise FixtureSetupError(phase) from exc


@pytest.fixture(autouse=True)
def device(connection, request):
    runner = getattr(request.config, "p05", None)
    name = request.node.name
    transport = connection.transport
    if request.node.get_closest_marker("manual_hw") and not (runner and runner.args.manual_hw):
        pytest.skip("manual_hw")
    if name == "test_14_timeout" and not isinstance(transport, VirtualDeviceTransport):
        pytest.skip("requires virtual lost reply")
    previous = getattr(transport, "timeout_on", None)
    if name == "test_05_toggle" and previous:
        pytest.skip("lost-reply run uses test_14_timeout")
    connection.case = name
    try:
        reset(connection, "setup")
        connection.phase = "call"
        if name == "test_14_timeout":
            transport.timeout_on = "TOGGLE"
        yield connection
    finally:
        if isinstance(transport, VirtualDeviceTransport):
            transport.timeout_on = previous
        reset(connection, "teardown")
