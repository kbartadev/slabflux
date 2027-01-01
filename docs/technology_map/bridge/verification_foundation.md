# Foundation: Formal Verification Architecture (`slabflux/bridge/verification.hpp`)

> **Header status:** No `slabflux/bridge/verification.hpp` header is currently present in `include/`; this document grounds the bridge verification and synchronization invariants in the existing `include/slabflux/bridge/` headers.

## 1. Theoretical & Hardware Foundation
Across lock-free bridge boundaries, correctness relies on compile-time structural constraints and hardware-enforced memory ordering rather than runtime locking:
- **Seqlock Tear-Free Verification (`bridge_sync.hpp`)**: `bridge_base::try_read_wide` enforces an even-sequence invariant (`(s1 & 1) == 0`) before reading 1024 floats via AVX-512 `_mm512_load_ps`/`_mm512_storeu_ps`, fences with `SLAB_COMPILER_BARRIER()` and `_mm_lfence()`, and re-verifies `s1 == shared_state->sequence.load(std::memory_order_acquire)` after the copy. Writers serialize via `compare_exchange_strong` (even -> odd), optionally issue `_mm_sfence()` when `NeedsSFence` is true, and release `seq + 2`.
- **Compile-Time Ring & Pipeline Invariants (`conduit_primitives.hpp`)**: `simd_ring_buffer` enforces power-of-two `ContextSize` via `static_assert((ContextSize & (ContextSize - 1)) == 0)` for branchless bitmask indexing and packs `[32-bit Version | 32-bit Index]` into `coordination_gate` to prevent ABA hazards. `signal_multiplexer` expands subsystem broadcasts at compile time via `std::apply` and fold expressions.
- **Causal LSN Ordering (`authoritative_bridge.hpp`, `engine_pulse.hpp`)**: `authoritative_bridge::on_raw_frame` and `pulse_execution_context::reserve_next` assign monotonic Logical Sequence Numbers (`lsn`) so durable journaling, engine execution, and delta broadcasts remain strictly ordered.

## 2. Grounding in Codebase
- [`include/slabflux/bridge/authoritative_bridge.hpp`](../../../include/slabflux/bridge/authoritative_bridge.hpp): `authoritative_bridge<Input, State, Context, Engine, Replicator, Journal>::on_raw_frame`.
- [`include/slabflux/bridge/bridge_sync.hpp`](../../../include/slabflux/bridge/bridge_sync.hpp): `wide_state_slab` (`alignas(64)`), `bridge_base<ConduitType, InputType, NeedsSFence>` (`try_read_wide`, `publish`), `spsc_data_bridge`, `mpmc_data_bridge`, `spsc_event_bridge`, `mpmc_event_bridge`.
- [`include/slabflux/bridge/conduit_primitives.hpp`](../../../include/slabflux/bridge/conduit_primitives.hpp): `operator|`, `signal_multiplexer<Subsystems...>`, `simd_ring_buffer<Dim, ContextSize>` (`coordination_gate`, `process_signal`, `peek_historical`).
- [`include/slabflux/bridge/engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp): `pulse_shared_state` (`alignas(64)`), `pulse_execution_context`, `spsc_data_bridge<InputType, RingCapacity = 128>`.

## 3. References
1. **Sutter, H.** (2019). *C++ Concepts: The Core*.
2. **Kahn, A. B.** (1962). *Topological sorting of large networks*. Communications of the ACM.
3. **Hoare, C. A. R.** (1969). *An Axiomatic Basis for Computer Programming*. Communications of the ACM.
