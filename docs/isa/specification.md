# OpenSM assembly ISA

The text format uses one instruction per line, comma-separated operands, uppercase mnemonics, and `#` comments. Case-sensitive labels start with an ASCII letter or underscore and continue with letters, digits, or underscores. A label may share a line with an instruction. Labels map to zero-based instruction indexes. Each instruction retains its source line for diagnostics.

Registers `r0` through `r31` hold unsigned 32-bit values, and `p0` through `p7` hold booleans. All registers are writable. The CLI initializes register, predicate, and memory state to zero. The reference API also accepts caller-supplied lane and memory state. M1 executes every instruction across all lanes in the warp until a uniform `HALT`.

`MOVI` accepts unsigned 32-bit decimal and `0x` or `0X` hexadecimal immediates. Addresses use `[rA]`, `[rA + n]`, or `[rA - n]` with a decimal magnitude and a signed 32-bit effective offset. The assembler rejects malformed operands, unknown mnemonics, duplicate labels, empty programs, and branch labels that do not identify an instruction.

| Instruction form | Architectural effect for each executing lane | Support |
| --- | --- | --- |
| `ADD rD, rA, rB`, `SUB rD, rA, rB`, `MUL rD, rA, rB` | Write the low 32 bits of the sum, difference, or product | M1 |
| `AND rD, rA, rB`, `OR rD, rA, rB`, `XOR rD, rA, rB` | Write the bitwise result | M1 |
| `SHL rD, rA, rB`, `SHR rD, rA, rB` | Shift left or logically right by `rB & 31` | M1 |
| `MOV rD, rA`, `MOVI rD, imm` | Copy a register or immediate | M1 |
| `CMP pD, rA, rB` | Set the predicate to the result of equality | M1 |
| `LOAD rD, [rA + n]` | Read one aligned little-endian word at the global byte address | M1 |
| `STORE [rA + n], rS` | Write one aligned little-endian word to the global byte address | M1 |
| `BRA label` | Set the next PC to the label | M1 |
| `BR pA, label` | Set the next PC to the label if all lanes agree the predicate is true, else advance when all agree it is false | M1 uniform, M4 divergent |
| `BAR` | Wait at the block barrier generation | M4 scheduled |
| `HALT` | Halt the issuing warp and retain the halt instruction's PC | M1 |

A successful non-control instruction advances the PC by one. Fetching beyond the program raises an execution error. The M1 functional mode rejects BAR and mixed predicates. Successful instructions, including `HALT`, each count as one warp instruction. The CLI stops a program after one million successful warp instructions unless it already halted.

A memory effective address is the mathematical sum of the unsigned base and signed offset. The model rejects 32-bit address overflow and underflow, misalignment, and words extending past allocated memory. All lanes are checked before any lane can update state. Several lanes may load the same word. Several lanes storing the same word in one instruction raise an error. These rules give M1 a deterministic, race-free reference for later differential testing. Inter-warp memory ordering will be specified with the timed model.

The ISA defines effects. The M1 reference has no cycle counter. The [M2 timing design](../design/timing-and-scheduling.md) defines latency and writeback order for integer and uniform control instructions. M5 adds timed LOAD and STORE for global memory and LDS and STS for block-shared memory.

## M4 additions

- LANEID rD writes each executing lane's physical zero-based index. It is available
  in both functional and timing modes.
- BR pN, target, join permits a mixed predicate in scheduled simulation. Both labels
  must be forward, with target at or before join. Taken lanes execute before
  fall-through lanes and the masks merge before issuing the join instruction.
- BAR participates in the block barrier in scheduled simulation. BAR and HALT
  require a fully reconverged warp. The scheduled state machine and diagnostics
  are specified in the [timing design](../design/timing-and-scheduling.md).

## M5 additions

LDS rD, [rA + n] and STS [rA + n], rS use the same word and address rules
as LOAD and STORE, but select the block-shared address space. The [timed memory
specification](../design/memory-and-counters.md) defines visibility and latency.


## M6 additions

BLOCKID rD returns the zero-based grid block ID. WARPID rD returns the zero-based
warp ID within its block. Both write the same ID to every active lane. Functional
and M2 serial execution use ID zero. LANEID remains lane-local.
