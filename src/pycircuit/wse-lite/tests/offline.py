"""Test the runtime boundary with only locally built, matching binaries."""

import json
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

target = sys.argv[1]
build = Path("build/core" if target == "core" else "build") / "behavioral"
analyze = build / "wse-analyze"


def invoke(*cmd, success=True):
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=60)
    assert (proc.returncode == 0) == success, (proc.stdout, proc.stderr)
    return proc.stdout if success else proc.stderr


with TemporaryDirectory(dir="build") as tmp:
    root = Path(tmp)
    case = root / "program.json"
    case.write_text(json.dumps({"core_id": 0, "pe_id": 0, "instructions": [{"op": "TLOAD"}]}))
    launch = [sys.executable, "run.py", case, "--target", target]
    folder = root / "record"
    default = invoke(*launch, "--max-cycles", "2")
    captured = invoke(*launch, "--record", folder)
    for output in (default, captured):
        assert output.startswith("benchmark,") and output.count("\n") == 1
        assert ",cycles,2,setup_cycles,4," in output

    assert "cycle limit" in invoke(*launch, "--max-cycles", "1", success=False)
    invoke(*launch, "--record", folder, success=False)
    case.unlink()

    # The original workload and simulator process are both gone.
    trace = root / "offline.json"
    report = invoke(analyze, folder, trace)
    assert "pto,completed,1" in report
    assert "benchmark," not in report
    assert invoke(analyze, folder) == report
    events = json.loads(trace.read_text())["traceEvents"]
    assert [e["name"] for e in events if e.get("cat") == "pto"] == ["TLOAD"]

    with (folder / "outputs.bin").open("r+b") as file:
        file.seek(-1, 2)
        file.truncate()
    assert "FAIL offline analysis" in invoke(analyze, folder, success=False)

print(f"PASS {target} lifecycle, cycle limit and independent offline analysis")
