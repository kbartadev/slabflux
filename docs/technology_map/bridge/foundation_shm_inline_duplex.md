# Foundation: shm_inline_duplex.hpp

**Header:** [`include/slabflux/io/shm_inline_duplex.hpp`](../../../include/slabflux/io/shm_inline_duplex.hpp)

## 1. Theoretical & Hardware Foundation
For small-payload micro-bursts, copying frame metadata and payload inline into a contiguous shared-memory slot matrix avoids secondary arena dereferences and improves hardware prefetcher predictability.

Key hardware and concurrency mechanisms in `shm_inline_duplex`:
- **Cache-Line & Page Geometry**: `shm_inline_layout_synthesizer` rounds `transport::raw_tcp_frame` and `MaxPayloadSize` to 64-byte cache-line multiples (`SLOT_STRIDE`), while `shm_control_block` and `shm_data_matrix` are `alignas(4096)` page-aligned with `alignas(64)` atomic gates/acks to prevent false sharing.
- **Shadow-Cursor Flow Control**: Core-local `local_tx_cursor_` and `cached_tx_ack_` avoid reading the remote atomic acknowledgment except when the ring appears full (`local_tx_cursor_ - cached_tx_ack_ >= Capacity`).
- **Header Fusion & 512-bit Vector Copy**: `process_egress_burst` packs `connection_id` and `payload_length` into a single 64-bit store (`meta`), copies 64-byte payload chunks via AVX-512 `_mm512_loadu_si512` / `_mm512_storeu_si512`, issues `_mm_sfence()`, and publishes `local_tx_cursor_` with `std::memory_order_release`.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/io/shm_inline_duplex.hpp`](../../../include/slabflux/io/shm_inline_duplex.hpp) (namespace `slabflux::io`)
- **Verified Symbols & Invariants:**
  - `shm_inline_layout_synthesizer<Capacity, MaxPayloadSize>`: `PAGE_SIZE = 4096`, `FRAME_ALIGNED`, `SLOT_STRIDE`, `CTRL_SIZE`, `MATRIX_SIZE`.
  - `shm_inline_duplex<Capacity = 1024, MaxPayloadSize = 128>` (`alignas(64)`):
    - Enforces power-of-two `Capacity` via `static_assert((Capacity & (Capacity - 1)) == 0)`.
    - `struct alignas(64) shm_slot`: `transport::raw_tcp_frame frame`, `alignas(64) char payload[MaxPayloadSize]`, and `padding`.
    - `struct alignas(4096) shm_control_block`: `alignas(64)` atomics `physical_tx_gate`, `physical_tx_ack`, `physical_rx_gate`, `physical_rx_ack`.
    - `struct alignas(4096) shm_data_matrix`: `tx_slots[Capacity]` and `alignas(4096) rx_slots[Capacity]`.
    - `shm_inline_duplex(std::string_view prefix, bool primary)` maps `/<prefix>_inl_ctrl` and `/<prefix>_inl_data` via `::shm_open`, `::ftruncate`, and `::mmap(..., MAP_SHARED, ...)`.
    - `process_egress_burst(OutboundConduit& conduit)` pops up to 32 `core::tagged_pointer` items, writes fused 64-bit header metadata, copies payload with `_mm512_storeu_si512(_mm512_loadu_si512(...))`, executes `_mm_sfence()`, and updates `physical_tx_gate` / `physical_rx_gate` with `std::memory_order_release`.

## 3. References
1. Intel Corporation. *Intel® 64 and IA-32 Architectures Software Developer’s Manual* (Memory Ordering & AVX-512 Vector Operations).
