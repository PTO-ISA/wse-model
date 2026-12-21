"""Emit the fixed ports of a single shared Sync SRAM for the selected top."""

import sys
from pathlib import Path


def emit(cores):
    ports = []
    reads = []
    writes = []
    for n in range(cores):
        ports.append(f"a{n}: ac.bits[68], p{n}: ac.bits[601]")
        read = ", ".join(f"pe{i}=words[a{n}[{17 * i}:{17 + 17 * i}]]" for i in range(4))
        reads.append(f"Words({read})")
        for i in range(12):
            writes.append((n, i))

    results = "Words" if cores == 1 else f"tuple[{', '.join(['Words'] * cores)}]"
    lines = [
        "from program import Words",
        "import pycircuit as ac",
        "",
        "@ac.module",
        f"def SyncSram({', '.join(ports)}) -> {results}:",
        "    words: ac.table[131072, ac.u32] = 0",
        "    @ac.rule",
        "    def commit() -> None:",
        "        if " + " | ".join(f"p{n}[600:601]" for n in range(cores)) + ":",
    ]
    for n, i in writes:
        lo = 50 * i
        lines.extend(
            [
                f"            addr = p{n}[{lo + 32}:{lo + 49}]",
                f"            words[addr] = p{n}[{lo}:{lo + 32}] if p{n}[{lo + 49}:{lo + 50}] else words[addr]",
            ]
        )
    lines.append(f"    return {', '.join(reads)}")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    Path(sys.argv[2]).write_text(emit(1 if sys.argv[1] == "core" else 40))
