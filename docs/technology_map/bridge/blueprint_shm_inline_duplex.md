# Blueprint: shm_inline_duplex.hpp

**Header:** [`include/slabflux/io/shm_inline_duplex.hpp`](../../../include/slabflux/io/shm_inline_duplex.hpp)

## 1. Architectural Role
`shm_inline_duplex` implements a bidirectional, inline-payload shared-memory IPC channel tuned for micro-bursts of small frames. Instead of passing pointers across process boundaries, it copies aligned `transport::raw_tcp_frame` metadata and inline payload bytes directly into cache-line-strided shared slots, using core-local shadow cursors to minimize cross-core atomic traffic.

## 2. Core Components & API Quick-Reference
- **`slabflux::io::shm_inline_layout_synthesizer<Capacity, MaxPayloadSize>`**:
  - Computes page- and cache-line-aligned geometry constants:
    - `PAGE_SIZE = 4096`
    - `FRAME_ALIGNED = (sizeof(transport::raw_tcp_frame) + 63) & ~std::size_t(63)`
    - `SLOT_STRIDE = (FRAME_ALIGNED + MaxPayloadSize + 63) & ~std::size_t(63)`
    - `CTRL_SIZE = (64 * 4 + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1)`
    - `MATRIX_SIZE = (SLOT_STRIDE * Capacity * 2 + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1)`
- **`slabflux::io::shm_inline_duplex<Capacity = 1024, MaxPayloadSize = 128>`** (`alignas(64)`):
  - `Capacity` must be a power of 2 (`static_assert`).
  - **Nested Layout Types**:
    - `struct alignas(64) shm_slot`: `transport::raw_tcp_frame frame`, `alignas(64) char payload[MaxPayloadSize]`, and `padding` to `SLOT_STRIDE`.
    - `struct alignas(4096) shm_control_block`: four `alignas(64) std::atomic<std::size_t>` gates/acks (`physical_tx_gate`, `physical_tx_ack`, `physical_rx_gate`, `physical_rx_ack`).
    - `struct alignas(4096) shm_data_matrix`: `shm_slot tx_slots[Capacity]` and `alignas(4096) shm_slot rx_slots[Capacity]`.
  - **Lifecycle**:
    - `explicit shm_inline_duplex(std::string_view prefix, bool primary)` — Opens/creates `/<prefix>_inl_ctrl` and `/<prefix>_inl_data` via `shm_open` and `mmap(MAP_SHARED)`. When `primary` is true, unlinks stale segments, `ftruncate`s both, and zeroes mapped memory.
    - `~shm_inline_duplex() noexcept` — Unmaps both segments and closes file descriptors.
  - **Hot-Path Egress**:
    - `template <typename OutboundConduit> SLAB_FORCE_INLINE void process_egress_burst(OutboundConduit& conduit) noexcept` — Checks `local_tx_cursor_ - cached_tx_ack_ >= Capacity` (refreshing `cached_tx_ack_` with `acquire` only on apparent fullness), pops up to 32 `core::tagged_pointer` entries via `conduit.pop_batch`, packs `connection_id` and `payload_length` into `curr_slot->frame`, copies 64 bytes of `raw->data` into `curr_slot->payload` using `_mm512_loadu_si512` / `_mm512_storeu_si512`, issues `_mm_sfence()`, and publishes `local_tx_cursor_` via `memory_order_release` on `physical_tx_gate` (primary) or `physical_rx_gate` (secondary).

## 3. Integration & Constraints
- **SIMD & Payload Assumptions**: `process_egress_burst` performs a single 512-bit (`64`-byte) vector load/store per slot (`_mm512_loadu_si512` / `_mm512_storeu_si512`), requiring AVX-512F and valid 64-byte readable `raw->data` / writable `curr_slot->payload` buffers.
- **Cache-Line Isolation**: Local cursors (`local_tx_cursor_`, `local_rx_cursor_`) and each atomic gate/ack in `shm_control_block` are 64-byte aligned to avoid false sharing.
- **POSIX Only**: Uses `<sys/mman.h>`, `shm_open`, and `ftruncate`; throws `std::runtime_error` on descriptor or mapping failure.
- **Header & Related Docs**:
  - Header: [`include/slabflux/io/shm_inline_duplex.hpp`](../../../include/slabflux/io/shm_inline_duplex.hpp)
  - Component & Foundation: [`shm_inline_duplex.md`](shm_inline_duplex.md), [`foundation_shm_inline_duplex.md`](foundation_shm_inline_duplex.md)
