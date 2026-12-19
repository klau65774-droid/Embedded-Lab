"""Standalone negative controls, isolated from the normal regression."""
import os
from argparse import Namespace
from pathlib import Path

import pytest

from autotest.__main__ import Recorder
from autotest.errors import TransportError
from autotest.protocol import DeviceClient
from autotest.report import save
from autotest.stress import run_stress
from autotest.transport import VirtualDeviceTransport


class NegativeControls(VirtualDeviceTransport):
    first_reset = True
    sample = None
    probe = False

    def write_raw(self, data):
        if self.first_reset and data == b"RESET\n":
            self.first_reset = False
            self.out.append((0, b"ERR CMD\n"))
            return
        if self.sample is not None and data == b"STATUS\n" and not self.probe:
            self.sample += 1
            if self.sample == 101:
                self.out.append((0, b"BROKEN\n"))
                return
            if self.sample == 301:
                self.probe = True
                return
            if self.sample == 501:
                raise TransportError("simulated disconnect")
            if self.sample == 701:
                self.out.append((0, b"OK LED=ON INTERVAL=2000\n"))
                return
        if data == b"STATUS\n":
            self.probe = False
        super().write_raw(data)


def main():
    os.environ["PYTEST_DISABLE_PLUGIN_AUTOLOAD"] = "1"
    port = NegativeControls(timeout=0.02)
    client = DeviceClient(port)
    runner = Recorder(client, Namespace(seed=None, dirty_failure=False, manual_hw=False))
    port.open()
    try:
        code = int(pytest.main(["-q", "--tb=short", "tests/test_device.py::test_01_connect",
                                "tests/test_device.py::test_02_status"], plugins=[runner]))
        port.sample = 0
        stress = run_stress(client)
    finally:
        port.close()
    summary = {k: sum(c["outcome"] == k for c in runner.cases.values())
               for k in ("passed", "failed", "skipped", "incomplete")}
    summary["exit_code"] = code
    result = dict(target_mode="SIMULATED", backend="NegativeControls", run_fault=None,
                  hardware_status="UNVERIFIED_HW，未实测（待硬件上板验收）",
                  pytest=summary, cases=runner.cases, manual_hw="not run", stress=stress)
    save(Path("evidence/sim/mixed"), result, client.events)
    assert code == 1 and runner.cases["test_01_connect"]["faults"][0]["category"] == "FLAKY"
    assert runner.cases["test_01_connect"]["faults"][0]["seq"] == 1
    assert runner.cases["test_02_status"]["outcome"] == "passed"
    assert [stress[k] for k in ("total", "ok", "proto_fail", "timeout", "transport_err")] == [
        1000, 996, 2, 1, 1]
    print("Negative control counts captured", stress)


if __name__ == "__main__":
    main()
