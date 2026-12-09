# Draft memory and counters specification

M2 implements total cycles, issued and retired instructions, and in-flight stall cycles. The last metric counts cycles where the single pending slot stays occupied after writeback, so it has no per-register dependency attribution. The [M2 timing design](timing-and-scheduling.md) specifies these counters and trace order.

M3 adds per-warp stall reasons and SM no-issue cycles. RAW and WAW are dependency stalls. Control covers drain and redirect, and structural covers unavailable units. These warp-cycle counts may exceed the total SM cycles. See the [M3 sampling rules](timing-and-scheduling.md#m3-resident-warps-and-scoreboarding).

The M1 reference uses flat, byte-addressed global memory and no timing. M5 adds timed paths for global accesses and defines a distinct block-scoped shared address space. Only active lanes generate requests. A global coalescer groups lane requests by aligned segment within a warp instruction, records byte coverage, and emits transactions in increasing segment-address order. The segment size, cache-line size, and access granularity will be explicit so validation can attribute transaction changes to the correct level.

The planned global path is per-SM L1, shared L2, then DRAM. Cache capacity, line size, associativity, service latency, allocation/write policy, and queue capacity belong to the configuration and the experiment manifest. DRAM starts as a deterministic bounded service model with explicit latency and bytes per cycle. Shared requests use a separate word-interleaved bank model. The service duration depends on how many distinct words target each bank; broadcast behavior and store conflicts will be specified with the implementation. Define ordering and visibility explicitly before testing conflicting accesses, barriers, and multi-SM workloads.

| Metric | Proposed definition |
| --- | --- |
| Total cycles | Number of processed simulation cycles, through the final completion |
| Instructions issued / retired | Count dynamic warp-level issue / retirement events separately |
| IPC | Issued warp instructions divided by total cycles; include SM count with aggregate totals |
| Active-lane utilization | Sum of active lanes at issue divided by issued warp instructions times configured warp size |
| Warp occupancy | Resident warp slots sampled at the readiness phase, divided by provisioned slots and cycles |
| Pipeline utilization | Busy unit-cycles divided by provisioned unit-cycles, reported per unit class |
| Dependency / structural / memory stalls | Count warp-cycles blocked by each primary readiness reason; publish reason precedence and distinguish global no-issue cycles |
| L1/L2 hit rate | Hits divided by lookups at that level, reported separately per level |
| Memory traffic | Transactions and bytes at each interface, with requested lane bytes reported separately |
| Scheduler fairness | Maximum consecutive eligible cycles without issue and issue-count distribution per warp |

Report undefined rates as null in JSON and empty in CSV. Version both export schemas. Trace records should use integer simulated cycles and stable ordering keys. Trace enablement should leave architectural outcomes and counters unchanged.
