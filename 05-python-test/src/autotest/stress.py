import time
from math import ceil

from .errors import DeviceTimeoutError, ProtocolError, TransportError
from .protocol import DEFAULT


def stats(values):
    ordered = sorted(values)
    n = len(ordered)
    result = {"min": ordered[0] if n else None, "max": ordered[-1] if n else None}
    for percent in (50, 95, 99):
        result[f"p{percent}"] = ordered[ceil(n * percent / 100) - 1] if n else None
    result["R_99_50"] = result["p99"] / result["p50"] if result["p50"] else None
    return result


def run_stress(client):
    counts = dict(ok=0, proto_fail=0, timeout=0, transport_err=0)
    all_ms, ok_ms = [], []
    client.phase = "stress"
    start = time.perf_counter()
    for index in range(1, 1001):
        client.case = f"stress-{index:04}"
        pos = len(client.events)
        try:
            actual = client.request("STATUS", DEFAULT)
            if actual != DEFAULT:
                client.events[pos].fault = "SUT_LOGIC"
                bucket = "proto_fail"
            else:
                bucket = "ok"
        except DeviceTimeoutError:
            bucket = "timeout"
        except TransportError:
            bucket = "transport_err"
        except ProtocolError:
            bucket = "proto_fail"
        elapsed = client.events[pos].elapsed_ms
        all_ms.append(elapsed)
        counts[bucket] += 1
        if bucket == "ok":
            ok_ms.append(elapsed)
    duration = time.perf_counter() - start
    if sum(counts.values()) != len(all_ms) or len(all_ms) != 1000:
        raise RuntimeError("sample conservation")
    return dict(total=len(all_ms), **counts, duration_s=duration,
                failure_rate=1 - counts["ok"] / 1000, timeout_rate=counts["timeout"] / 1000,
                percentile_method="nearest-rank (1-based ceil(p*n), no interpolation)",
                latency_ok_ms=stats(ok_ms), latency_all_ms=stats(all_ms))
