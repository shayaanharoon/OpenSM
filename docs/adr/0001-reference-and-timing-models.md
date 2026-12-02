# ADR 0001 — Independent functional reference and explicit cycle model

**Status** Accepted in M0

A timing error can appear as a functional error, and two engines that share state-transition logic can agree on the same bug. OpenSM will share its decoded instruction format and static program metadata between engines. The functional reference owns its own state and independently implements per-lane semantics. The cycle engine owns its own state, latency, resource arbitration, and events.

M2 uses an explicit simulation tick with deterministic phase ordering and stable event tie-breakers. This makes cycle-level tests readable and exposes stalls without reconstructing skipped cycles. An event-driven engine could improve host performance across long idle spans; adopting it would require equivalence tests for readiness, event order, and every per-cycle counter.

Keeping execution logic independent increases maintenance cost when adding ISA features. Require opcode fixtures and differential tests with each timed ISA addition. Keep tooling minimal in M0 so setup can be validated without downloading a test framework. Adopt GoogleTest with the M1 instruction suite.
