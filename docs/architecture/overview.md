# Architecture specification

OpenSM models a configurable GPU with one or more streaming multiprocessors (SMs). A dispatcher assigns an entire thread block to one SM when its resident resources allow admission. Threads within the block are grouped into warps. A partially filled warp carries a valid-lane mask. Start with eight lanes and support 32 once lane-mask and boundary tests cover the wider configuration.

Architectural state comprises lane-local integer and predicate registers, warp program counters and masks, and logically scoped memory. Timed state comprises resident warp slots, pending writes and completions, issue arbitration, execution-unit capacity, and memory queues. The dispatcher tracks block ownership and stable IDs. Registers and predicates are separate namespaces. Memory transactions carry an originating warp and instruction identifier for attribution.

| Subsystem | Boundary and rationale |
| --- | --- |
| ISA | Parse text once into typed decoded instructions with source locations. A stable representation lets both engines consume the same program. |
| Functional reference | Execute against its own lane and memory state. Compare results against the timing engine without depending on its scoreboard or scheduler. |
| Core and execution | Own simulated cycles, SM and warp residency, execution units, and writeback. A single deterministic clock makes cause and effect testable with small traces. |
| Scheduler | Choose among eligible warps from a stable snapshot. Separating eligibility from selection makes policy comparisons use the same hazard rules. |
| Memory | Translate masked lane accesses to transactions beneath the architectural address-space boundary. This permits later cache and DRAM changes without changing assembly. |
| Statistics | Observe issue, retirement, and memory events. Enabling a trace must preserve machine behavior and ordering. |

The [minimal profile](../../configs/minimal.json) runs the M1 functional model with one SM, one warp, and eight active lanes. The [baseline profile](../../configs/baseline.json) proposes four SMs with up to eight resident warps each and remains reserved for later milestones. A decoded instruction uses an instruction-index PC. The M1 warp stops at `HALT`. A timed run will finish after all participating threads halt and outstanding work drains.

See the [ISA](../isa/specification.md) and [functional reference design](../design/functional-reference.md) for implemented M1 behavior. The [timing and scheduling design](../design/timing-and-scheduling.md) and [memory and counters design](../design/memory-and-counters.md) describe later milestones.
