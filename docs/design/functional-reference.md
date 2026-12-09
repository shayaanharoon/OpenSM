# M1 functional reference model

M2 needs a way to check whether adding timing changes architectural results. M1 defines a reference model for one warp, with one instruction index and independent integer and predicate state per lane. Both engines can consume the assembler's typed decoded program. The reference alone owns its functional state updates, so a later scheduler or writeback bug cannot also change the reference result.

The assembler resolves labels after decoding and retains physical line numbers. A `Program` is constructed only by the assembler, and consumers see a read-only instruction span. Register operands and branch targets therefore enter execution already checked. This keeps malformed source handling outside the functional instruction path and gives the cycle engine the same decoded inputs for comparison.

All lanes are active throughout an M1 run. Uniform branches update the warp PC once. A mixed predicate raises an error until the reconvergence design is implemented. Memory instructions validate every lane's word address before committing any effects. Rejecting same-word stores prevents M1 from accidentally defining race behavior based on the host loop order. The model uses explicit little-endian loads and stores so behavior is independent of host byte order.

The reference can start with seeded lane registers, predicates, and memory. Its caller-owned state exposes the PC, instruction count, halt flag, and final values for exact comparisons. Failed instructions preserve that state at the last successful instruction. The cumulative instruction limit handles loops and also lets a test resume with a higher limit. A limit fault says the reference exhausted its budget. Timed deadlock detection will need evidence about whether future completion or dispatch events can make progress.

## Configuration

The functional CLI accepts exactly three positive integer JSON fields.

| Field | M1 values |
| --- | --- |
| `sm_count` | `1` |
| `warp_size` | `1`–`8` |
| `resident_warps_per_sm` | `1` |

The default matches [minimal.json](../../configs/minimal.json). [baseline.json](../../configs/baseline.json) is a future research configuration and is rejected by M1. The CLI starts with 64 KiB of zero-filled flat global memory and prints the completed warp instruction count and each lane's final `r0`. The C++ API exposes complete state and accepts caller-sized memory.

Verification covers every executable M1 opcode, parser errors with source locations, unchanged state on failed instructions, configuration validation, and deterministic execution. M2 checks hand-calculated timing traces and compares timed final state against this reference. See the [timing specification](timing-and-scheduling.md).
