# WSE-Lite replay on pyCircuit

Use the pyCircuit checkout pinned in [pycircuit.lock.json](pycircuit.lock.json).
Set `PYCIRCUIT_ROOT` to that checkout and `PYC_BUILD_DIR` to its native build
if it lives outside the default `.pycircuit_out/build` directory. The generated
C++ simulator needs a C++20 compiler and a process stack limit that permits
64 MiB for transactional table updates.

```sh
bash test.sh --target core
bash test.sh --target soc
bash tests/test-node.sh
bash test.sh --no-build --case workloads/ffn_allgather --trace build/ffn.json
bash test.sh --no-build --case workloads/ffn_allgather --clock-only
```

## Execution boundary

[Decision 0008](../../../docs/decisions/0008-wse-lite-execution-boundary.md)
assigns all microarchitectural state transitions to the pyCircuit device.

| Component | Responsibility |
| --- | --- |
| `loader/` | Decode and validate the static program, receive counts, POST operands and CalReg maintenance images. |
| `driver/` | Reset, preload, start once, advance the clock and exit on completion, fault or a requested cycle limit. |
| `model/` | Fetch, issue, synchronization, memory visibility, DMA, network arbitration, Calendar launch and retirement, device completion. |
| `interface/` | Map generated ports, recognize terminal faults and optionally record changes to sampled pins. |
| `analysis/` | Replay samples in a separate process for reference checks, statistics and Chrome traces. |
| `run.py` | Prepare the input, wait for the simulator to exit, then run any requested analysis. The original `driver/pypto.py` command forwards here. |

Startup seals the load ports until reset. The simulator discards its decoded
host image before the first execution cycle. During execution only the clock
changes. Unknown control values, device faults and simultaneous writes to one
Sync SRAM word abort execution. The current interface checks the last condition
before the rising edge. It cannot choose a winning write or supply read data.

## Running and recording

Default replay prints a benchmark line. `--clock-only` is retained as an
explicit spelling of this mode. Use `--max-cycles N` to bound a potentially
deadlocked input. Without this option the driver waits for completion or a
fault. The old observer-based progress watchdog has been removed.

```sh
# Build the simulator by itself. No analysis sources are required.
bash build.sh --target soc --sim-only
python3 run.py workloads/mixed --max-cycles 200

# Build both executables. These examples use the same build.
bash build.sh --target soc
python3 run.py workloads/mixed --verify
python3 run.py workloads/mixed --trace build/mixed.json
python3 run.py workloads/mixed --record build/mixed-samples
build/behavioral/wse-analyze build/mixed-samples build/replayed.json
```

`--verify` and `--trace` record to a temporary directory by default.
`--record DIR` keeps the immutable input and sampled output blocks in a new
directory. This option alone skips analysis. Use the matching build of
`wse-analyze` on trusted local captures. The binary records use the native
output layout and are specific to that build and target. For standalone runs,
use `--target core --core-id N` and `build/core/behavioral/wse-analyze`.

`setup_cycles` includes reset, preload and start. `cycles` counts execution
from cycle 1 through observed completion, including device-side CalReg
installation. `wall_seconds` covers execution and optional capture I/O.
It excludes image preparation, initialization and offline analysis.

## Simulation scope

- This target uses the 40-node mesh. The standalone core uses a pyCircuit
  test peer for GET responses and PUT acknowledgements. Flags produced by
  omitted cores are treated as external completions in standalone mode.
- The preload format has 4,096 addresses. Each PE can load 4,095 decoded
  instructions followed by a halt. The maintenance image can hold 4,095
  entries followed by an empty entry. The loader rejects overflow. These
  are simulator limits. The PE PC remains 32 bits.
- Sync SRAM retains the ideal 512 KiB multiport model. Reads see the last
  committed state. SIGNAL and DMA notifications become visible on the next
  cycle. `scripts/sync_ports.py` generates the fixed pyCircuit ports at build
  time for the selected target.
