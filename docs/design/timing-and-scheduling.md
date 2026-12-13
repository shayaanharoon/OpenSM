# Timing, pipeline, and scheduling specification

## M2 single-SM datapath

M2 models one SM and one resident warp, with in-order issue and one instruction in flight. The assembler resolves instructions before the simulation. The warp's instruction-index PC selects a decoded instruction, and lane operands are read at issue. The simulator captures the instruction's result and holds it in a pending slot for its configured latency. Register, predicate, PC, and halt changes become architectural only at retirement.

```mermaid
flowchart TD
    Program["Decoded program"] --> Issue["Fetch and issue"]
    Warp["Warp PC and lane state"] --> Issue
    Issue --> Execute["ALU and control"]
    Execute --> Pending["Pending instruction slot"]
    Pending --> Retire["Retire and write back"]
    Retire --> Warp
    Issue --> Observe["Counters and optional trace"]
    Retire --> Observe
```

Serial issue provides a cycle-level baseline with no bypass network or scoreboard. It stalls regardless of whether the next instruction reads a pending result. M3 distinguishes structural pressure from register dependencies with overlapping work and multiple resident warps.

## Cycle contract

| Phase within cycle C | M2 behavior |
| --- | --- |
| Complete and write back | Advance the pending slot by one cycle. If it is due, commit the whole instruction and record retirement. |
| Fetch and issue | If the warp is running and the slot is free, fetch at the current PC and issue one instruction. This may happen in the cycle that freed the slot. |
| Account | Count the processed cycle. A still-occupied slot contributes one in-flight stall cycle. Stop after the cycle in which HALT retires. |

An instruction issued at cycle `C` with latency `L` retires at cycle `C + L`. Its PC remains current until retirement. Taken branches redirect fetch in the retirement cycle. Conditional branches require the same predicate value in every active lane. HALT retains its own PC, counts as an issued and retired instruction, and does not fetch a successor.

An issue-time fault preserves previously retired state. Reaching the cycle budget with instructions still pending discards unretired effects. The reference API retains the last retired architectural state, and a new call starts a fresh clock and pending slot. A budget fault is a run bound. Deadlock detection comes with later timed events and barriers.

| Latency class | Opcodes | Default cycles |
| --- | --- | --- |
| ALU | ADD, SUB, AND, OR, XOR, SHL, SHR, MOV, MOVI, CMP | 1 |
| Multiply | MUL | 3 |
| Control | BRA, BR, HALT | 1 |

The M2 serial baseline accepts integer operations and uniform control flow. The scheduled path implements [SIMT control and barriers](#m4-simt-control-and-block-barriers) and [timed memory](memory-and-counters.md).

The launch fields are the same as for the [M1 functional reference](functional-reference.md). `simulate` additionally accepts an optional `timing` object with `alu_latency`, `multiply_latency`, `control_latency`, and `cycle_limit`. Omitted values use the defaults above and a limit of 1,000,000 cycles. All values are positive integers. Latencies fit in 32 bits and the cycle limit in 64 bits. See [timed.json](../../configs/timed.json) for an example with four-cycle multiplication.

## Hand-calculated example

The [timed multiply example](../../examples/timed_multiply.osm) uses two immediate moves followed by a dependent multiply and a halt. With default latencies it processes seven cycles, retires four warp instructions, and counts two cycles blocked by the pending multiply.

| Cycle | Retirement | Issue |
| --- | --- | --- |
| 0 | — | MOVI at PC 0 |
| 1 | MOVI at PC 0 | MOVI at PC 1 |
| 2 | MOVI at PC 1 | MUL at PC 2 |
| 3–4 | — | Blocked by the pending MUL |
| 5 | MUL at PC 2 | HALT at PC 3 |
| 6 | HALT at PC 3 | — |

The optional trace records the cycle index and instruction PC for every issue and retirement. If both occur in the same cycle, retirement comes first in the trace. The final state and counters are identical with tracing enabled or disabled.

## M3 resident warps and scoreboarding

M3 adds one to eight resident warps on one SM. All warps are admitted at cycle zero and run the same decoded program. Each warp owns independent lane state, a fetch PC, a scoreboard, and an in-order retirement queue. M3 shares the M2 execution semantics and latency classes. Each ALU, multiplier, and control unit accepts one instruction at a time and becomes available again at its execution completion. The SM can issue at most one instruction per cycle across all three units.

```mermaid
flowchart TD
    Heads["Resident warp instruction heads"] --> Ready["Scoreboard and unit readiness"]
    Ready --> Select["Warp policy"]
    Select --> Execute["ALU, multiply, or control"]
    Execute --> Retire["Per-warp in-order retirement"]
    Retire --> Heads
    Retire --> Ready
```

1. At the start of a cycle, retire completed queue heads. A younger result that finished first waits for older work in its own warp. When several heads can retire, select the smallest global issue cycle and repeat until no eligible head remains.
2. Sample each live warp's next instruction and the unit availability after writeback. A pending write to any source is RAW. A pending write to a destination is WAW. The scoreboard covers integer and predicate registers. Both types of reservations clear at retirement.
3. Issue one eligible warp. Capture its operand values immediately, reserve its destination and execution unit, and enqueue its result. Capturing values makes a later write to an earlier instruction's source safe. Branches and HALT wait for earlier instructions from the same warp to retire, then stop that warp's fetch until their own retirement.
4. End after the final HALT retires, or report a cycle-budget fault. On issue or budget failure, each warp retains the architectural state of its retired prefix.

| Counter | Sampling rule |
| --- | --- |
| RAW, WAW, control, structural | Warp-cycles sampled before arbitration. Each blocked warp contributes at most one reason, in that precedence order. Control covers drain and redirect. Structural covers an occupied execution unit. |
| No-issue cycles | Cycles with at least one live warp after retirement in which the scheduler issues nothing. A policy can leave a ready pending warp unselected. |
| Issued and retired | One event per dynamic warp instruction. The optional trace includes the stable warp ID and records retirement before issue within the same cycle. |

`simulate` uses M3 when `resident_warps_per_sm` is greater than one or `timing.scheduler` is explicitly supplied. Multi-warp runs default to `round_robin`. A single warp with no explicit scheduler uses the M2 serial baseline. The functional `run` command continues to accept one warp and rejects timing fields. See [multiwarp.json](../../configs/multiwarp.json) for a runnable profile.

| Policy | M3 selection |
| --- | --- |
| `round_robin` | Scan from the slot after the last issue, wrap by stable warp ID, and choose the first eligible warp. Begin at warp zero. |
| `greedy_then_oldest` | Reissue the last selected warp if eligible. Otherwise choose the earliest-admitted eligible warp with stable ID as the tie-breaker. |
| `oldest_ready` | On each decision select the earliest-admitted eligible warp with stable ID as the tie-breaker. All admission cycles match in M3, so the smallest ready ID wins. |
| `two_level` | Round-robin within an active set initialized to the first two warps. Visit active slots in ID order. Replace a halted or dependency/control-blocked active warp with the lowest-ID ready pending warp when one exists. Structural conflicts keep the affected warp active. |

The two-warp multiply example produced the following results with the same program, warp count, and execution latencies. Each run retired eight warp instructions and ended with 42 in every lane's `r0`. Both warps fit in the two-level active set for this test.

| Policy | Total cycles | No-issue cycles |
| --- | ---: | ---: |
| Round-robin | 12 | 3 |
| Greedy-then-oldest | 10 | 1 |
| Oldest-ready | 11 | 2 |
| Two-level | 12 | 3 |

The M7 adaptive memory-aware policy favors ready compute and shared-memory instructions while the local memory port or shared fabric is busy. A warp that stays ready for four cycles without issuing moves into the highest priority class. Ties use round-robin order. See the [experiment methodology](../research/methodology.md). M4 implements the control flow and barriers below. A cycle-budget fault is distinct from deadlock detection.


## M4 SIMT control and block barriers

An annotated branch BR pN, target, join may split its current active mask. For a
nonuniform predicate, push the parent mask, the join PC, and the deferred fall-through
mask. Execute the taken mask first. Drain that path at the join before resuming the
deferred mask. After the deferred path drains at the same join, restore the parent
mask and issue the join instruction once. A nested join can equal its parent's join.
All register and predicate updates are masked. LANEID returns the physical
zero-based lane index, including on a partial mask.

The annotation requires a forward target no later than the forward join. While a
frame is active, control flow must stay between its fall-through PC and join,
inclusive. A nested split must specify a join within its parent. A plain BR continues to
require a uniform predicate within the current mask. A partial path cannot issue
BAR or HALT. The scheduler handles a draining join as a control stall. The trace
prints a decimal bitmask for partial issues and retirements, with lane zero at bit
zero. A missing mask denotes full warp participation.

All resident warps form one block. A fully reconverged BAR arrives at retirement and
waits at the following PC. All launch participants must reach the same static BAR
for each generation. The last arrival releases the generation before the same
cycle's issue decision. Different BAR PCs within one generation are a deadlock
error. If every remaining warp waits and a participant halted without arriving, the
engine reports barrier deadlock. A warp running indefinitely can instead exhaust
the cycle budget. Barrier warp-cycles count waiting warps after retirement and
release. On a fault, lane state retains the committed prefix. A new API invocation
starts with empty control stacks and barrier state and cannot resume an interrupted
SIMT region.

An annotated branch or BAR selects scheduled execution in the CLI even with one
warp. Use the [divergence example](../../examples/divergence.osm) with
[divergence.json](../../configs/divergence.json) to see nested paths with a shared
join.


## M6 grid dispatch and shared clock

M6 runs the same decoded program across a grid of blocks. Block IDs follow input
order. An SM admits one block at a time, provided the block fits its resident warp
capacity. Each block owns its warp state, barrier generations, and shared bytes.
The SM's private L1 persists between blocks. On each device cycle the engine
performs retirement on all occupied SMs, admits queued blocks to free SMs, then
runs the issue decision on each occupied SM. Each phase visits SMs by increasing
ID. A completion can free an SM for a replacement block on the same cycle.

```mermaid
flowchart TD
    Blocks["Queued blocks"] --> Dispatch["Block dispatcher"]
    Dispatch --> SM0["SM 0 and private L1"]
    Dispatch --> SM1["SM 1 and private L1"]
    SM0 --> Fabric["Shared L2 and DRAM"]
    SM1 --> Fabric
```

Grid traces include SM, block, and warp IDs. The CLI also prints each block's
admission and completion cycle. Grid no-issue counts are occupied SM-cycles
with no issue, so concurrent stalls can make this count exceed device cycles.
An idle SM without a block contributes no sample. Fabric-blocked warp-cycles
count warps whose otherwise ready memory instruction needs the busy shared path.

`sm_count` accepts 1–32, `block_count` accepts 1–1024 and defaults to one, and
`warps_per_block` defaults to `resident_warps_per_sm`. One block must fit entirely
on one SM. The [grid example](../../examples/grid_dispatch.osm) with
[grid.json](../../configs/grid.json) issues six warp instructions across three
blocks in five device cycles. SMs 0 and 1 run blocks 0 and 1 at cycle zero,
and SM 0 takes block 2 at cycle two.
