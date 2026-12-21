"""A single start must suffice with no reference observers or live inputs."""

import json
import subprocess
import sys
from pathlib import Path

target = sys.argv[1]
base = Path("build") / f"autonomy-{target}"
base.mkdir(exist_ok=True)
driver = [sys.executable, "driver/pypto.py"]


def run(path, *flags, error=None):
    result = subprocess.run(
        [*driver, path, "--target", target, *flags], capture_output=True, text=True, timeout=120
    )
    if error is not None:
        assert result.returncode != 0 and error in result.stderr, (result.stdout, result.stderr)
        return
    assert result.returncode == 0, result.stderr
    fields = result.stdout.splitlines()[-1].split(",")[1:]
    counters = dict(zip(fields[::2], fields[1::2], strict=True))
    if "--clock-only" in flags:
        assert result.stdout.startswith("benchmark,")
    return int(counters["cycles"]), int(counters["setup_cycles"])


def compare(path, *args):
    trace = base / "trace.json"
    observed = run(path, *args, "--trace", trace)
    assert run(path, *args, "--clock-only") == observed
    return json.loads(trace.read_text())["traceEvents"]


def write(data):
    path = base / "workload.json"
    path.write_text(json.dumps(data))
    return path


# A writer on another PE (and on SoC another core) must be visible exactly
# one cycle later, including the highest legal word and the zero-reset value.
signal = {"op": "SIGNAL", "offset": 524284, "value": 33}
wait = dict(signal, op="WAIT_FLAG")
writer = {"core_id": 0, "pe_id": 0, "instructions": [signal]}
reader = {
    "core_id": 39 if target == "soc" else 0,
    "pe_id": 3,
    "instructions": [wait],
}
events = compare(write({"pes": [writer, reader]}))
waiting = next(e for e in events if e["name"] == "WAIT_FLAG")
assert waiting["ts"] + waiting["dur"] == 3
reader["instructions"] = [signal]
run(write({"pes": [writer, reader]}), "--clock-only", error="simultaneous writes")

# Both ends of the SRAM can be written together. Inactive lanes also
# address word zero and must leave a concurrent store to it intact.
zero = dict(signal, offset=0, value=42)
writer["instructions"] = [zero, wait]
reader["instructions"] = [signal, dict(zero, op="WAIT_FLAG")]
events = compare(write({"pes": [writer, reader]}))
assert [e["dur"] for e in events if e["name"] == "WAIT_FLAG"] == [1, 1]

# The final preload address is reserved for halt. Refuse overflow before
# running, even with all optional reference checks disabled.
writer["instructions"] = [{"op": "TLOAD"}] * 4096
run(write({"pes": [writer]}), "--clock-only", error="exceeds 4095 instructions")
if target == "core":
    writer["instructions"].pop()
    full = write({"pes": [writer]})
    assert run(full) == run(full, "--clock-only") == (4096, 4098)

if target == "soc":
    compare("workloads/calendar_allreduce")
    mixed = Path("workloads/mixed")
    program = json.loads((mixed / "workload.json").read_text())
    schedule = mixed / "calreg.json"
    # Delay every member past installation. No launch is possible until
    # the first PE's PC reaches POST. Other PE streams remain independent.
    for pe in program["pes"]:
        if pe["instructions"][0]["op"] == "CALENDAR_POST_RECEIVE":
            pe["instructions"][:0] = [{"op": "TLOAD"}] * 12
    events = compare(write(program), "--calreg", schedule)
    launch = next(e for e in events if e["name"] == "Launch")
    assert launch["ts"] == 13, launch
    assert any(e["name"] == "Await POST" for e in events)

    # Let the receiver request launch first. Alignment must still wait
    # for the delayed sender to post before either endpoint starts RX.
    receiver = program["pes"][1]["instructions"]
    del receiver[:12]
    events = compare(write(program), "--calreg", schedule)
    assert [e["ts"] for e in events if e["name"] == "Launch"] == [4]
    assert sorted(e["ts"] for e in events if e["name"] == "Accept") == [5, 13]
    posted = [e["ts"] for e in events if e["name"] == "Post RX"]
    assert len(posted) == 2 and posted[0] == posted[1] > 13
    receiver[0]["expected_bytes"] = 0
    run(write(program), "--calreg", schedule, error="incorrect remote receive threshold")
else:
    compare("workloads/pto_mixed", "--core-id", "0")

print(f"PASS autonomous {target} completion, observer independence and Sync SRAM")
