# Blueprint: shm_duplex.hpp

**Header:** [`include/slabflux/io/shm_duplex.hpp`](../../../include/slabflux/io/shm_duplex.hpp)

## 1. Architectural Role
`shm_duplex` is a bidirectional POSIX shared-memory IPC transport in `namespace slabflux::io`. It maps separate control (`/<prefix>_ctrl`) and data (`/<prefix>_data`) shared-memory segments into both processes, hoisting primary/secondary ring pointer assignments at construction time so `process_egress_burst` and `process_ingress_burst` execute branch-free against `OutboundConduit` and `InboundConduit`.

## 2. Core Components & API Quick-Reference

- **Class `alignas(64) shm_duplex<std::size_t Capacity = 512>`**:
  - Compile-time check: `static_assert((Capacity & (Capacity - 1)) == 0)`.
  - **Constants**: `SLOT_STRIDE = 2048`, `MASK = Capacity - 1`.
  - **Nested Structs**:
    - `struct alignas(64) shm_slot`: holds `transport::raw_tcp_frame frame` padded to `SLOT_STRIDE` (`2048` bytes).
    - `struct alignas(4096) shm_control_block`: four cache-line-aligned atomics (`alignas(64) std::atomic<std::size_t> tx_tail, tx_head, rx_tail, rx_head`).
    - `struct alignas(4096) shm_data_matrix`: `shm_slot tx_slots[Capacity]` followed by `alignas(4096) shm_slot rx_slots[Capacity]`.
  - **Constructor & Destructor**:
    - `explicit shm_duplex(std::string_view name_prefix, bool is_primary)`: opens/creates `/<name_prefix>_ctrl` and `/<name_prefix>_data` via `shm_open` + `ftruncate` (primary) and `mmap(..., PROT_READ | PROT_WRITE, MAP_SHARED, ...)`. Primary zeroes both segments and wires TX/RX pointers symmetrically with secondary. Throws `std::runtime_error` on failure.
    - `~shm_duplex() noexcept`: `munmap`s segments, closes file descriptors, and if `is_primary_`, calls `::shm_unlink` on both names.
  - **`template <typename OutboundConduit, typename PoolType> SLAB_FORCE_INLINE void process_egress_burst(OutboundConduit& egress_conduit, PoolType& pool) noexcept`**:
    Checks available TX ring space (refreshing `local_tx_head_` from `remote_tx_head_` with `acquire` only when full), pops up to `32` `core::tagged_pointer` items from `egress_conduit`, writes `connection_id` and `payload_length` in a single 64-bit store, copies `raw_packet->data` using 64-byte `_mm512_storeu_si512` / `_mm512_loadu_si512` loops plus `std::memcpy` for the remainder, issues `_mm_sfence()`, calls `pool.release_batch(release_ptrs, pulled)`, and publishes `local_tx_tail_` with `std::memory_order_release`.
  - **`template <typename InboundConduit> SLAB_FORCE_INLINE void process_ingress_burst(InboundConduit& ingress_conduit) noexcept`**:
    Refreshes `local_rx_tail_` from `remote_rx_tail_` (`acquire`) when empty, packs up to `32` `core::tagged_pointer` handles (`src_idx`, `&source_slots[src_idx].frame`) into `InboundConduit::value_type` (calling `embed_symmetry` or `anchor_to_lightcone` if present), pushes via `ingress_conduit.push_batch`, and publishes `local_rx_head_` with `std::memory_order_release`.

## 3. Integration & Constraints
- **Power-of-Two Capacity**: `Capacity` must be a power of 2 (`512` by default).
- **Name Prefix Buffer**: `ctrl_name_` and `data_name_` are 128-byte buffers (`/<prefix>_ctrl`, `/<prefix>_data`).
- **Role Symmetry**: Exactly one process must pass `is_primary = true` (which creates, truncates, zeroes, and unlinks on exit) and the peer must pass `is_primary = false`.
- **SIMD Requirement**: `process_egress_burst` uses `_mm512_storeu_si512` and `_mm512_loadu_si512` unconditionally, requiring AVX-512F target support at compile time.
- **Header & Dependencies**: [`include/slabflux/io/shm_duplex.hpp`](../../../include/slabflux/io/shm_duplex.hpp), [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp), [`include/slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp).
