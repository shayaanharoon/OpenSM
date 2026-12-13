# Memory and counters specification

M2 implements total cycles, issued and retired instructions, and in-flight stall cycles. The last metric counts cycles where the single pending slot stays occupied after writeback, so it has no per-register dependency attribution. The [M2 timing design](timing-and-scheduling.md) specifies these counters and trace order.

M3 adds per-warp stall reasons and SM no-issue cycles. RAW and WAW are dependency stalls. Control covers drain and redirect, and structural covers unavailable units. These warp-cycle counts may exceed the total SM cycles. See the [M3 sampling rules](timing-and-scheduling.md#m3-resident-warps-and-scoreboarding).

## M5 timed memory

The scheduled SM has one serialized memory port spanning global and shared accesses.
An instruction waits for older work from its warp to retire before entering the port.
That warp waits until memory retires, while other warps can issue to available compute
units. The port becomes reusable in the retirement cycle. A load captures the most
recent retired store's value, and a store updates backing bytes at retirement. Across
warps, the port's arbitration order determines memory order. BAR provides a block-wide
point after each participating warp's earlier memory effects have retired.

Only active lanes supply addresses. The engine validates all active words before
starting the access. Words are four bytes, aligned and little-endian. Address addition
is checked against the unsigned 32-bit range and the allocated region. Several lanes
may load the same word. Two active stores to the same word in one instruction fault
before either writes. The C++ API accepts a caller-owned BlockMemory. The CLI starts
each run with 64 KiB of global and 4 KiB of shared memory, both zeroed.

### Global memory

LOAD and STORE group active lanes by aligned cache line and service the lines in
ascending address order. Each line contributes one transaction, including when
several lanes access identical addresses. Global memory is backed by a single byte
array. L1 and L2 model tags and timing and are cold at each new simulation.

A read probes L1, then L2 on an L1 miss. An L2 miss reads one line from DRAM. An L1
miss installs the tag in both caches. Each write probes both caches and writes through
to DRAM, transferring only the bytes covered by its coalesced transaction. Writes
leave cache tags unchanged. Both caches are direct-mapped. DRAM service comprises
the fixed DRAM latency plus the ceiling of transferred bytes divided by bytes per cycle.
Different lines of the same instruction are serviced serially, so their latencies add.

### Shared memory

LDS and STS use block-shared storage. Address word index modulo the configured bank
count selects the bank. A bank services one distinct word per cycle and can broadcast
identical loads. Latency is the base shared latency plus the largest number of distinct
words assigned to any bank minus one. Shared accesses leave the global hierarchy untouched.

| Memory setting | Default |
| --- | ---: |
| line_bytes | 32 |
| l1_lines | 32 |
| l2_lines | 128 |
| l1_latency | 2 |
| l2_latency | 8 |
| dram_latency | 40 |
| dram_bytes_per_cycle | 16 |
| shared_banks | 8 |
| shared_latency | 1 |

Set the top-level memory object in a simulation profile to enable this path. Omitted
fields use the defaults. Line size accepts powers of two from 4 to 4096 bytes.
Cache sizes accept 1–4096 lines, shared bank counts accept 1–64, and latency and bandwidth
values are positive 32-bit integers. See [memory.json](../../configs/memory.json)
and [memory_roundtrip.osm](../../examples/memory_roundtrip.osm). The example
retired 10 warp instructions in 116 cycles. It generated three global
transactions, read 32 DRAM bytes, wrote 32 DRAM bytes, and recorded two shared bank
conflict cycles. Every lane ended with 42.

The model reports issued memory instructions, coalesced transactions, L1 and L2 probes,
DRAM bytes in each direction, shared bank conflict cycles, and memory-blocked warp-cycles.
A warp is memory-blocked while its own operation occupies its SM's port or a local
operation prevents its next memory instruction from issuing.

### M6 shared memory fabric

Each SM has a private L1 and one memory instruction slot. All SMs share the L2
tags, DRAM timing, and device-global bytes. An all-L1-hit load or a block-shared
operation can proceed independently of the shared fabric. Global stores and
loads with at least one L1 miss acquire the fabric for the full modeled instruction
latency. Other requests wait without allocating tags or sampling load values.
An eligible request wins in ascending SM order within a cycle. The fabric
has one service slot, so it models contention with backpressure and has no
independent request queue. Tag updates for a fabric access are visible to the
next fabric access after service completes.

Stores update device-global bytes at retirement. Loads sample the latest
retired values at issue, and all SMs retire before any SM issues that cycle.
BAR synchronizes warps belonging to one block. Shared bytes are private to each
block and follow it through dispatch.

## Metrics and planned exports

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
