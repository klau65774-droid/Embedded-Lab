import argparse
import math
import os
import random
from pathlib import Path

import pytest

from .errors import TransportError, category
from .protocol import DeviceClient
from .report import save
from .stress import run_stress
from .transport import PySerialTransport, SubprocessCliTransport, VirtualDeviceTransport


class Recorder:
    def __init__(self, client, args):
        self.client, self.args = client, args
        self.cases = {}

    def pytest_configure(self, config):
        config.p05 = self
        config.dirty_failure = self.args.dirty_failure

    def pytest_collection_modifyitems(self, items):
        if self.args.seed is not None:
            random.Random(self.args.seed).shuffle(items)

    @pytest.hookimpl(wrapper=True)
    def pytest_runtest_makereport(self, item, call):
        rep = yield
        case = self.cases.setdefault(item.name, dict(outcome="incomplete", faults=[]))
        if rep.failed:
            fault = category(call.excinfo.value) if call.excinfo else "HARNESS"
            case["outcome"] = "failed"
            events = self.client.events
            seq = None
            matching = [(i, e) for i, e in enumerate(events, 1)
                        if e.case == item.name and e.phase == rep.when]
            if matching:
                seq, event = next((pair for pair in reversed(matching) if pair[1].fault == fault),
                                  matching[-1])
                if self.args.dirty_failure and item.name == "test_16_dirty" and rep.when == "call":
                    fault = "HARNESS"
                elif fault == "SUT_LOGIC" and not event.fault:
                    event.fault = fault
            case["faults"].append(dict(phase=rep.when, category=fault, seq=seq))
        elif case["outcome"] != "failed":
            if rep.skipped:
                case["outcome"] = "skipped"
            elif rep.when == "call":
                case["outcome"] = "passed"
        return rep


def options():
    parser = argparse.ArgumentParser()
    parser.add_argument("run", choices=["run"])
    parser.add_argument("--mode", choices=["sim", "hw"], required=True)
    parser.add_argument("--port")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--timeout", type=float, default=0.2)
    parser.add_argument("--cli-bin", type=Path)
    parser.add_argument("--manual-hw", action="store_true")
    parser.add_argument("--seed", type=int)
    parser.add_argument("--inject-bug", choices=["range_upper"])
    parser.add_argument("--inject-timeout-on", choices=["TOGGLE"])
    parser.add_argument("--inject-delay-ms", type=int, default=0)
    parser.add_argument("--dirty-failure", action="store_true")
    parser.add_argument("--archive", choices=["bug_fixed"])
    args = parser.parse_args()
    if not math.isfinite(args.timeout) or args.timeout <= 0 or args.baud <= 0 or args.inject_delay_ms < 0:
        parser.error("invalid timing or baud")
    if args.mode == "hw":
        if not args.port or args.cli_bin:
            parser.error("hw requires --port and excludes --cli-bin")
    elif args.port or args.manual_hw:
        parser.error("port and manual unplug require hw")
    if args.cli_bin and args.cli_bin.is_absolute():
        parser.error("use a relative CLI path")
    experiments = [args.inject_bug, args.inject_timeout_on, args.inject_delay_ms,
                   args.dirty_failure, args.archive, args.seed is not None]
    if any(experiments) and (args.mode == "hw" or args.cli_bin):
        parser.error("experiments require virtual mode")
    if sum(map(bool, experiments)) > 1:
        parser.error("run one experiment per archive")
    if not Path("tests/test_device.py").is_file():
        parser.error("run from the P05 project root")
    return args


def target(args):
    folder = Path("evidence") / args.mode
    if args.mode == "hw":
        return PySerialTransport(args.port, args.baud, args.timeout), folder
    if args.cli_bin:
        return SubprocessCliTransport(args.cli_bin, args.timeout), folder / "p01_cli"
    for flag, name in ((args.inject_bug, "bug_repro"), (args.archive, "bug_fixed"),
                       (args.inject_timeout_on, "timeout_toggle"),
                       (args.inject_delay_ms, f"delay_{args.inject_delay_ms}ms"),
                       (args.dirty_failure, "dirty_failure"),
                       (args.seed is not None, f"shuffle_{args.seed}")):
        if flag:
            folder /= name
            break
    return VirtualDeviceTransport(args.timeout, args.inject_bug, args.inject_timeout_on,
                                  args.inject_delay_ms), folder


def main():
    args = options()
    transport, folder = target(args)
    client = DeviceClient(transport)
    recorder = Recorder(client, args)
    mode = "HARDWARE" if args.mode == "hw" else "SIMULATED"
    status = "UNVERIFIED_HW，未实测（待硬件上板验收）"
    fault, code, stress = None, None, None
    os.environ["PYTEST_DISABLE_PLUGIN_AUTOLOAD"] = "1"
    try:
        transport.open()
        if args.mode == "hw":
            status = "HARDWARE，串口已打开，验收状态待确认"
        flags = ["-q", "--tb=short", "tests"]
        if args.manual_hw:
            flags.append("-s")
        code = int(pytest.main(flags, plugins=[recorder]))
        if code in (0, 1):
            stress = run_stress(client)
        else:
            fault = "HARNESS"
    except TransportError:
        fault = "INFRA"
    finally:
        try:
            transport.close()
        except TransportError:
            fault = "INFRA"

    cases = recorder.cases
    summary = {k: sum(c["outcome"] == k for c in cases.values())
               for k in ("passed", "failed", "skipped", "incomplete")}
    summary["exit_code"] = code
    result = dict(target_mode=mode, hardware_status=status,
                  backend=type(transport).__name__, run_fault=fault,
                  settings={k: v for k, v in vars(args).items() if k not in ("port", "cli_bin")},
                  pytest=summary, cases=cases, stress=stress,
                  manual_hw=cases.get("test_manual_plug", {}).get("outcome", "not run"))
    save(folder, result, client.events)
    print(folder.as_posix(), summary, stress)
    return int(bool(fault or code or summary["incomplete"] or not stress or stress["ok"] != 1000))


if __name__ == "__main__":
    raise SystemExit(main())
