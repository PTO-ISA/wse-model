"""Run WSE-Lite. Optionally verify recorded pins after the simulator exits."""

import argparse
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

from loader.pypto import encode


def execute(args, source, directory):
    first = args.core_id or 0
    build = Path(__file__).resolve().parent / "build"
    if args.target == "core":
        build /= "core"
    binaries = build / "behavioral"
    command = [binaries / "wse-task"]
    if args.target == "core":
        command.extend(["--core-id", str(first)])
    if args.max_cycles:
        command.extend(["--max-cycles", str(args.max_cycles)])
    if directory is not None:
        directory.mkdir()
        (directory / "program.txt").write_text(f"{first}\n{source}")
        command.extend(["--capture", directory / "outputs.bin"])
    if args.check_fault:
        # Include six more samples after the failing edge for the freeze test.
        command.extend(["--fault-tail", "6"])

    simulation = subprocess.run(command, input=source, text=True, capture_output=True)
    expected = 2 if args.check_fault else 0
    if simulation.returncode != expected:
        sys.stderr.write(simulation.stderr or "Expected device fault was not observed\n")
        return simulation.returncode or 1

    if args.trace or args.verify or args.check_fault:
        analysis = [binaries / "wse-analyze", directory]
        if args.trace:
            analysis.append(args.trace)
        result = subprocess.run(analysis)
        if result.returncode:
            return result.returncode
    sys.stdout.write(simulation.stdout)
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="workload file or capture directory")
    parser.add_argument("--target", choices=("core", "soc"), default="soc")
    parser.add_argument("--core-id", type=int, choices=range(40), metavar="N")
    parser.add_argument("--calreg", type=Path, help="override the case's calreg.json")
    parser.add_argument("--max-cycles", type=int, help="stop if execution exceeds this cycle count")
    parser.add_argument("--trace", type=Path, help="verify and export a Chrome trace offline")
    parser.add_argument("--record", type=Path, help="keep samples in a new directory")
    parser.add_argument("--verify", action="store_true", help="run offline checks and statistics")
    parser.add_argument("--clock-only", action="store_true", help="default mode, no capture")
    parser.add_argument("--check-fault", action="store_true", help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.core_id is not None and args.target != "core":
        parser.error("--core-id requires --target core")
    if args.max_cycles is not None and not 1 <= args.max_cycles < 2**64:
        parser.error("--max-cycles requires a positive 64-bit count")
    analyze = args.trace or args.verify or args.check_fault
    if args.clock_only and (analyze or args.record):
        parser.error("--clock-only excludes recording and analysis")
    if args.check_fault and (args.target != "soc" or args.trace):
        parser.error("fault injection requires SoC without trace")
    if args.record and args.trace and args.trace.resolve().is_relative_to(args.record.resolve()):
        parser.error("write the trace outside the capture directory")
    core = (args.core_id or 0) if args.target == "core" else None
    try:
        source = encode(args.input, core, args.trace, args.calreg, args.check_fault)
        if not analyze or args.record:
            return execute(args, source, args.record)
        with TemporaryDirectory(prefix="wse-") as tmp:
            return execute(args, source, Path(tmp) / "capture")
    except (ValueError, KeyError, TypeError, OSError) as error:
        parser.error(f"{args.input}: {error}")


if __name__ == "__main__":
    raise SystemExit(main())
