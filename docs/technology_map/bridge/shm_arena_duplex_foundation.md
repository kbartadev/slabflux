# Foundation: SHM Arena Duplex ([`slabflux/io/shm_arena_duplex.hpp`](../../../include/slabflux/io/shm_arena_duplex.hpp))

## 1. Theoretical & Hardware Foundation
When sharing pointer-addressed data across `/dev/shm` between separate Linux processes, Address Space Layout Randomization (ASLR) causes each process to map shared memory at a different virtual base address, invalidating raw 64-bit pointers across process boundaries. `shm_arena_duplex` neutralizes ASLR without serialization loops via relative offset encoding:
- **Pointer Relativization**: On egress, 64-bit process-local addresses (`batch[i].get_address()`) are converted into 32-bit offsets relative to `arena_base_ptr_` (`static_cast<uint32_t>(absolute_ptr - arena_base_ptr_)`), allowing a peer process to reconstruct its local address as `local_arena_base + shm_offset`.
- **Cache-Line & Page Isolation**: `zero_copy_descriptor` is `alignas(64)` (64 bytes), and `shm_control_block` places each atomic gate/ack (`physical_tx_gate`, `physical_tx_ack`, `physical_rx_gate`, `physical_rx_ack`) on its own 64-byte cache line inside a `4096`-byte page-aligned block to prevent false sharing across cores.
- **Shadow-Cursor Batching**: Core-local `local_tx_cursor_` and `cached_tx_ack_` defer reading `remote_tx_ack_` until the local view indicates capacity exhaustion, amortizing cross-core atomic loads over up to 32-item bursts.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/io/shm_arena_duplex.hpp`](../../../include/slabflux/io/shm_arena_duplex.hpp) (namespace `slabflux::io`)
- **Verified Symbols & Invariants:**
  - `shm_arena_layout_synthesis<Capacity>`: `PAGE_SIZE = 4096`, `CTRL_SIZE`, `SLOT_SIZE = 64`, `MATRIX_SIZE`.
  - `zero_copy_descriptor` (`alignas(64)`): `uint32_t shm_offset`, `uint16_t payload_length`, `uint16_t connection_id`, `uint64_t sequence_number`, `char padding[48]`.
  - `shm_arena_duplex<Capacity = 4096>` (`alignas(64)`):
    - `static_assert((Capacity & (Capacity - 1)) == 0)` (`MASK = Capacity - 1`).
    - `shm_control_block` (`alignas(4096)`) and `shm_data_matrix` (`alignas(4096)` with `tx_slots[Capacity]` and `alignas(4096) rx_slots[Capacity]`).
    - `shm_arena_duplex(std::string_view prefix, bool primary, uint8_t* arena_base)`: asserts `arena_base_ptr_` via `core::slab_anchor_assert`, maps `/<prefix>_ar_ctrl` and `/<prefix>_ar_data` via `::shm_open`, `::ftruncate`, and `::mmap(..., MAP_SHARED, ...)`, and hoists role-specific TX/RX pointers.
    - `process_egress_burst(OutboundConduit& conduit)`: pops up to 32 `core::tagged_pointer` items, writes `shm_offset` and `sequence_number`, and publishes `local_tx_cursor_` to `local_tx_gate_` with `std::memory_order_release`.

## 3. References
1. **Drepper, U.** (2007). *What Every Programmer Should Know About Memory*. Red Hat, Inc. (Section on Shared Memory and Virtual Memory architectures).
2. **Linux Kernel Organization**. *Documentation/vm/hugetlbpage.txt*. (Shared Memory mapping algorithms and boundary constraints).
3. **Kemerlis, R. B., et al.** (2014). *ret2dir: Rethinking Kernel Isolation*. USENIX Security Symposium. (ASLR mechanics and virtual-to-physical translation considerations).
