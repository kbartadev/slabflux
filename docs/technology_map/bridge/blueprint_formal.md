# Blueprint: Formal Verification Architecture

**Headers:** [`include/slabflux/bridge/authoritative_bridge.hpp`](../../../include/slabflux/bridge/authoritative_bridge.hpp), [`include/slabflux/bridge/bridge_sync.hpp`](../../../include/slabflux/bridge/bridge_sync.hpp), [`include/slabflux/bridge/conduit_primitives.hpp`](../../../include/slabflux/bridge/conduit_primitives.hpp), [`include/slabflux/bridge/engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp)

## 1. Architectural Role
Documents the formal concurrency invariants, memory-ordering contracts, and compile-time structural assertions enforced across the `bridge` headers to guarantee tear-free reads, ABA-free ring coordination, and deterministic LSN progression without heap allocation.

## 2. Core Components & API Quick-Reference

### Seqlock Consistency (`bridge_sync.hpp`)
- **`wide_state_slab::sequence`** enforces even = unlocked, odd = write in progress.
- **Writer (`bridge_base::publish`)**: Acquires via `compare_exchange_strong(seq, seq + 1, memory_order_release, memory_order_acquire)`, executes `logic.process(...)`, updates `last_lsn` (`memory_order_relaxed`), emits `_mm_sfence()` when `NeedsSFence == true`, and releases via `sequence.store(seq + 2, memory_order_release)`.
- **Reader (`bridge_base::try_read_wide`)**: Rejects odd `s1`, brackets 64x `_mm512_load_ps` copies with `SLAB_COMPILER_BARRIER()` + `_mm_lfence()`, and succeeds only if `s1 == sequence.load(memory_order_acquire)`.

### ABA-Free Versioned Gate (`conduit_primitives.hpp`)
- **`simd_ring_buffer<Dim, ContextSize>`**:
  - `static_assert((ContextSize & (ContextSize - 1)) == 0)` guarantees power-of-two masking.
  - `coordination_gate` (`std::atomic<uint64_t>`) packs `[32-bit Version | 32-bit Index]` and increments the version on every `compare_exchange_strong(gate_val, new_gate, memory_order_release, memory_order_acquire)` with bounded `_mm_pause()` exponential backoff (`1U << (retries & 3)`).

### SPSC Acquire/Release Pairing (`engine_pulse.hpp`)
- **`spsc_data_bridge<InputType, RingCapacity>`**:
  - `send()` pairs `read_head.load(acquire)` with `write_head.store(release)`, rejecting writes when `(current_w - current_r) >= RingCapacity`.
  - `consume()` pairs `write_head.load(acquire)` with `read_head.store(release)` and `state.last_lsn.store(release)`, separated by `asm volatile("" ::: "memory")`.

### Authoritative LSN Ordering (`authoritative_bridge.hpp`)
- **`authoritative_bridge::on_raw_frame`**: Enforces strict per-frame ordering: `journal.reserve_slot()` -> `context.reserve_next()` -> `journal.commit_slot()` -> `engine.process_input(frame->payload, lsn)` -> conditional `broadcaster.scatter_delta(delta, lsn)` -> `context.commit(lsn)`.

## 3. Integration & Constraints
- **Zero Dynamic Allocation**: All hot-path operations (`on_raw_frame`, `publish`, `process_signal`, `send`, `consume`) operate strictly on pre-allocated or stack-local storage.
- **Headers**: [`authoritative_bridge.hpp`](../../../include/slabflux/bridge/authoritative_bridge.hpp), [`bridge_sync.hpp`](../../../include/slabflux/bridge/bridge_sync.hpp), [`conduit_primitives.hpp`](../../../include/slabflux/bridge/conduit_primitives.hpp), [`engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp)
- **Related Docs**: [foundation_formal.md](foundation_formal.md), [verification.md](verification.md), [foundation_verification.md](foundation_verification.md)
