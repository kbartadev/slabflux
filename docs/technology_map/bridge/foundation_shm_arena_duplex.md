# Foundation: shm_arena_duplex.hpp

**Header:** [`include/slabflux/io/shm_arena_duplex.hpp`](../../../include/slabflux/io/shm_arena_duplex.hpp)

## 1. Theoretical & Hardware Foundation
Sharing pointer-linked data structures across OS process boundaries over POSIX shared memory (`/dev/shm`) breaks under Address Space Layout Randomization (ASLR), because identical shared-memory segments are mapped at different virtual base addresses in each process. `shm_arena_duplex` resolves this without serialization loops by storing 32-bit offsets relative to a shared arena base (`absolute_ptr - arena_base_ptr_`).

To minimize cross-core cache-coherency traffic (Request For Ownership / RFO stalls) between the transmitting and receiving processes:
- **Cache-Line Isolation**: Control-plane atomic gates and acknowledgments (`physical_tx_gate`, `physical_tx_ack`, `physical_rx_gate`, `physical_rx_ack`) are each aligned to 64 bytes (`alignas(64)`) inside a 4096-byte page-aligned `shm_control_block`.
- **Core-Local Shadow Cursors**: Each side maintains core-local `local_tx_cursor_` / `cached_tx_ack_` and `local_rx_cursor_` / `cached_rx_gate_` registers, reading the remote atomic acknowledgment only when the ring appears full.
- **Acquire/Release Publication**: Egress batches update `zero_copy_descriptor` slots first and then publish `local_tx_cursor_` with `std::memory_order_release`, pairing with `std::memory_order_acquire` on the remote consumer's acknowledgment load.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/io/shm_arena_duplex.hpp`](../../../include/slabflux/io/shm_arena_duplex.hpp) (namespace `slabflux::io`)
- **Verified Symbols & Invariants:**
  - `shm_arena_layout_synthesis<Capacity>`: `constexpr` layout constants (`PAGE_SIZE = 4096`, `CTRL_SIZE`, `SLOT_SIZE = 64`, `MATRIX_SIZE`).
  - `zero_copy_descriptor` (`alignas(64)`): 64-byte descriptor with `uint32_t shm_offset`, `uint16_t payload_length`, `uint16_t connection_id`, `uint64_t sequence_number`, and `char padding[48]`.
  - `shm_arena_duplex<Capacity = 4096>` (`alignas(64)`):
    - Enforces power-of-two `Capacity` via `static_assert((Capacity & (Capacity - 1)) == 0)`.
    - `shm_control_block` (`alignas(4096)`) and `shm_data_matrix` (`alignas(4096)` with `tx_slots[Capacity]` and `alignas(4096) rx_slots[Capacity]`) mapped via `::shm_open`, `::ftruncate`, and `::mmap(..., PROT_READ | PROT_WRITE, MAP_SHARED, ...)`.
    - `shm_arena_duplex(std::string_view prefix, bool primary, uint8_t* arena_base)` validates `arena_base_ptr_` via `core::slab_anchor_assert` and hoists role-specific TX/RX pointers (`remote_tx_ack_`, `local_tx_gate_`, `local_tx_slots_`, `remote_rx_gate_`, `local_rx_ack_`, `local_rx_slots_`).
    - `process_egress_burst(OutboundConduit& conduit)` pops up to 32 `core::tagged_pointer` entries via `conduit.pop_batch`, encodes `shm_offset = static_cast<uint32_t>(absolute_ptr - arena_base_ptr_)` and `sequence_number = batch[i].tag()`, and publishes `local_tx_cursor_` with `std::memory_order_release`.

## 3. References
1. Levine, John R. *Linkers and Loaders*, Morgan Kaufmann, 2000 (Relocation & ASLR).
