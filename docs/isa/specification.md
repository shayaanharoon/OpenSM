# Draft ISA specification

The text format uses one instruction per line, comma-separated operands, case-sensitive labels, uppercase mnemonics, and `#` comments. Labels map to zero-based instruction indexes. Registers `r0` through `r31` hold unsigned 32-bit values, and `p0` through `p7` hold booleans. All registers are writable. Lane state starts at zero unless the launch fixture supplies initial values. The M1 interface may seed per-lane inputs and global memory directly from tests.

`MOVI` accepts decimal and hexadecimal unsigned 32-bit immediates. Memory offsets are signed 32-bit decimal immediates. Program parsing should reject out-of-range operands, unknown mnemonics, duplicate labels, and unresolved branch targets with a line number. Fetch beyond the program is an execution error.

| Instruction form | Architectural effect for each executing lane | First functional milestone |
| --- | --- | --- |
| `ADD rD, rA, rB`, `SUB rD, rA, rB`, `MUL rD, rA, rB` | Write the low 32 bits of the sum, difference, or product | M1 |
| `AND rD, rA, rB`, `OR rD, rA, rB`, `XOR rD, rA, rB` | Write the bitwise result | M1 |
| `SHL rD, rA, rB`, `SHR rD, rA, rB` | Shift left or logically right by `rB & 31` | M1 |
| `MOV rD, rA`, `MOVI rD, imm` | Copy a register or immediate | M1 |
| `CMP pD, rA, rB` | Set the predicate to the result of equality | M1 |
| `LOAD rD, [rA + offset]` | Read one aligned little-endian word at the global byte address | M1 |
| `STORE [rA + offset], rS` | Write one aligned little-endian word to the global byte address | M1 |
| `BRA label` | Set the next PC to the label | M1 |
| `BR pA, label` | Set the next PC to the label if the predicate is true, else advance | M1 uniform, M4 divergent |
| `BAR` | Wait at the block barrier generation | M4 |
| `HALT` | End participation of the issuing lanes | M1 |

Every successful non-control instruction advances the PC by one. A memory effective address is the mathematical sum of the unsigned base and signed offset. Reject overflow, misalignment, and accesses outside the allocated region before effects from the instruction. Coherence and the treatment of racing addresses require a later memory-model specification. For initial differential fixtures, use disjoint lane outputs or single-writer addresses.

The ISA defines effects; the timed model assigns their latency. Initial targets are one cycle for arithmetic other than multiplication, logic, moves, compare, and resolved control operations, with a three-cycle multiply. Memory completion depends on the selected service model and barrier release depends on block participation. M2 will lock the specific instruction subset and timing contract with hand-calculated tests.
