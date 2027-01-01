# Foundation: bridge_sync.hpp

**Header:** [`include/slabflux/bridge/bridge_sync.hpp`](../../../include/slabflux/bridge/bridge_sync.hpp)

## 1. Theoretical & Hardware Foundation
`bridge_sync.hpp` implements a NUMA-aware, seqlock-synchronized shared state bridge supporting both SPSC and MPMC conduits as well as zero-copy pooled event pointers:

- **NUMA-Local State Allocation**: `bridge_base` allocates `wide_state_slab` on the local NUMA node via `core::hardware_topology::allocate_on_local_node(sizeof(wide_state_slab))` and placement `new`.
- **Seqlock Tear-Free Wide Reads**: `wide_state_slab` isolates `sequence` (`alignas(64)`), `positions[1024]` (`alignas(64)`), and `last_lsn` (`alignas(64)`). In `try_read_wide()`, a reader loads `sequence` with `std::memory_order_acquire`, rejects odd (writer-active) values (`s1 & 1`), issues `SLAB_COMPILER_BARRIER()` (`std::atomic_signal_fence(std::memory_order_seq_cst)`) and `_mm_lfence()`, copies all 1024 floats in 64 AVX-512 iterations (`_mm512_load_ps` / `_mm512_storeu_ps`), reads `last_lsn` (`relaxed`), issues another compiler barrier + `_mm_lfence()`, and verifies `s1 == shared_state->sequence.load(std::memory_order_acquire)`.
- **Hybrid Spin/Futex Writer Synchronization**: `publish()` reserves an LSN via `context.reserve_next()`, acquires the seqlock by CAS-ing an even `sequence` to `seq + 1` (`compare_exchange_strong` with `release`/`acquire`), backs off with `_mm_pause()` for `retries < 32` and `slabflux::os::futex_wait` thereafter, executes `logic.process(in, lsn, shared_state->positions)`, updates `last_lsn`, conditionally issues `_mm_sfence()` when `NeedsSFence` is `true`, publishes `seq + 2` (`release`), and wakes waiters via `slabflux::os::futex_wake`.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/bridge/bridge_sync.hpp`](../../../include/slabflux/bridge/bridge_sync.hpp)
- **Verified Symbols & Invariants**:
  - `SLAB_COMPILER_BARRIER()` (`std::atomic_signal_fence(std::memory_order_seq_cst)`).
  - `slabflux::bridge::wide_state_slab` (`alignas(64)`): `sequence`, `positions[1024]`, `last_lsn`.
  - `slabflux::bridge::bridge_base<ConduitType, InputType, NeedsSFence>`: `try_read_wide`, `publish`.
  - Concrete bridges: `spsc_data_bridge<T, Size = 1024>` (`NeedsSFence = true`), `mpmc_data_bridge<T, Size = 1024>` (`NeedsSFence = false`), `spsc_event_bridge<T, Size = 1024>` (`NeedsSFence = true`, `core::scoped_ptr<T>&` + `Pool::deleter_fn`), `mpmc_event_bridge<T, Size = 1024>` (`NeedsSFence = false`, `core::scoped_ptr<T>&` + `Pool::deleter_fn`).

## 3. References
1. **Herlihy, Maurice, and Shavit, Nir**. (2008). *The Art of Multiprocessor Programming*. Morgan Kaufmann.
