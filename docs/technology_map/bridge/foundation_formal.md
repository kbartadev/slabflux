# Foundation: Formal Verification Models

## 1. Theoretical & Hardware Foundation
The `bridge` subsystem relies on lock-free and seqlock synchronization primitives whose correctness depends on strict state-machine invariants and memory-ordering properties suitable for model checking:

- **Seqlock Linearizability & Tear-Free Reads (`bridge_sync.hpp`)**: `wide_state_slab::sequence` alternates between even (unlocked) and odd (writer-active) states. Writers acquire the lock via `compare_exchange_strong(seq, seq + 1, release, acquire)` and release it with `seq + 2` (`release`). Readers (`try_read_wide`) bracket their AVX-512 copy with `acquire` loads of `sequence` and `_mm_lfence()` + `SLAB_COMPILER_BARRIER()`, rejecting any read where `sequence` is odd or changed across the read window.
- **SPSC Boundedness & Happens-Before (`engine_pulse.hpp`)**: `spsc_data_bridge` maintains `0 <= (write_head - read_head) <= RingCapacity`, with `write_head` and `read_head` paired via `std::memory_order_release` / `std::memory_order_acquire` so ring slots are never overwritten before consumption.
- **ABA-Free Versioned CAS Gate (`conduit_primitives.hpp`)**: `simd_ring_buffer::coordination_gate` packs `[32-bit Version | 32-bit Index]` into a 64-bit atomic word, incrementing the version on every CAS transition and enforcing `ContextSize` to be a power of 2 at compile time (`static_assert((ContextSize & (ContextSize - 1)) == 0)`).
- **Ordered Ingress State Machine (`authoritative_bridge.hpp`)**: `on_raw_frame` enforces the fixed causal sequence: reserve journal slot -> assign LSN -> commit journal slot -> execute engine update -> conditionally scatter delta -> commit LSN in context.

## 2. Grounding in Codebase
- **Headers**:
  - [`include/slabflux/bridge/authoritative_bridge.hpp`](../../../include/slabflux/bridge/authoritative_bridge.hpp)
  - [`include/slabflux/bridge/bridge_sync.hpp`](../../../include/slabflux/bridge/bridge_sync.hpp)
  - [`include/slabflux/bridge/conduit_primitives.hpp`](../../../include/slabflux/bridge/conduit_primitives.hpp)
  - [`include/slabflux/bridge/engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::bridge::wide_state_slab` (`sequence`, `last_lsn`), `bridge_base::try_read_wide`, `bridge_base::publish`.
  - `slabflux::bridge::spsc_data_bridge` (`write_head`, `read_head`, `send`, `consume`).
  - `slabflux::conduit::simd_ring_buffer<Dim, ContextSize>` (`coordination_gate`, `process_signal`, `peek_historical`).
  - `slabflux::bridge::authoritative_bridge::on_raw_frame`.

## 3. References
1. **Clarke, Edmund M., et al.** (1999). *Model Checking*. MIT Press.
2. **Baier, Christel, and Katoen, Joost-Pieter**. (2008). *Principles of Model Checking*. MIT Press.
