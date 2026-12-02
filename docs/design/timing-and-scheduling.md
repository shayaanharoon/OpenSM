# Draft timing, pipeline, and scheduling specification

At M2, begin with one SM, one resident warp, in-order issue, and at most one issue per cycle. Fetch from the decoded program and derive the candidate at the warp PC. The first model combines fetch and issue eligibility in a cycle. Text decoding happens before execution. Separate fetch or decode stage latencies can be introduced when a research question requires them.

| Phase within cycle C | Planned rule |
| --- | --- |
| Complete and write back | Apply completions due at or before C in stable order by due cycle, SM ID, then issue sequence. Release matching reservations. |
| Admission and readiness | Admit blocks when implemented and sample dependencies, barrier status, and unit/queue capacity. |
| Select and issue | Select from eligible candidates, capture source operands and active mask, reserve resources, and enqueue the completion. |
| Account and advance | Record outcomes and advance the cycle unless all warps and pending work have drained. |

An operation with latency L issued at C writes back at C + L, where L is at least one. A dependent instruction can issue in the writeback cycle. Latency and initiation interval are independent. An implementation that permits multiple in-flight writes must prevent younger overlapping destinations from overwriting the result out of program order. M3 starts with conservative warp-register reservations for RAW and WAW and captures sources at issue to avoid WAR. First-use tests will distinguish an occupied execution unit from a data dependency.

The cycle counter measures the number of cycle phases processed, including the final completion phase. With the first issue at cycle 0, a one-cycle operation completes at cycle 1. A dependent operation can issue at cycle 1. With no further work and that operation completing at cycle 2, the last processed cycle index is 2 and elapsed cycles are 3.

## Candidate policies

Eligibility is common to all policies. Use stable warp IDs as final tie-breakers. Warp age is time since admission, except where a policy explicitly uses ready waiting time.

| Policy | Proposed selection rule |
| --- | --- |
| Round-robin | Scan eligible resident slots cyclically from the slot after the last issued slot. Advance the cursor only on issue. |
| Greedy-then-oldest | Prefer the last issued warp while eligible; otherwise choose the eligible warp with the earliest admission cycle. |
| Oldest-ready | Choose the earliest admission cycle among eligible warps on every issue opportunity. |
| Two-level | Choose round-robin within a limited active set. Move a warp waiting on a long-latency event to the pending set and fill its slot from the oldest eligible pending warp. Define the promotion trigger and active-set size with the implementation. |
| Adaptive memory-aware | Use the outstanding memory queue occupancy to defer eligible memory-producing instructions above a pressure threshold when compute-only candidates are ready. Use oldest-ready within each class, and cap deferral using per-warp ready waiting time. Freeze thresholds and waiting rules before comparisons. |

M4 will specify the reconvergence token format, branch ordering and join points, and block barrier generations before implementing them. A cycle with zero issues can be valid while the machine awaits a known completion. Report deadlock if unfinished work remains with no eligible issue, enabled admission, or possible event that can advance the machine. A user-set cycle budget is a separate diagnostic.
