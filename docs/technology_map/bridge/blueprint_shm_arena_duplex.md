# Blueprint: shm_arena_duplex.hpp

**Header:** [`include/slabflux/io/shm_arena_duplex.hpp`](../../../include/slabflux/io/shm_arena_duplex.hpp)

## 1. Architectural Role
`shm_arena_duplex` provides a bidirectional POSIX shared-memory (`shm_open` + `mmap`) descriptor transport between a primary process and a joiner process. It translates process-local `core::tagged_pointer` addresses into `uint32_t` arena-relative offsets so shared-memory descriptors remain valid across ASLR address spaces.

## 2. Core Components & API Quick-Reference

### `slabflux::io::shm_arena_layout_synthesis<Capacity>`
- Compile-time layout constants: `PAGE_SIZE = 4096`, `CTRL_SIZE = (64 * 4 + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1)`, `SLOT_SIZE = 64`, `MATRIX_SIZE = (SLOT_SIZE * Capacity * 2 + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1)`.

### `slabflux::io::zero_copy_descriptor` (`alignas(64)`)
- **Fields**: `uint32_t shm_offset`, `uint16_t payload_length`, `uint16_t connection_id`, `uint64_t sequence_number`, `char padding[48]`.

### `slabflux::io::shm_arena_duplex<std::size_t Capacity = 4096>` (`alignas(64)`)
- **Constraint**: `static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be an exact power of 2")`.
- **Shared Segments**:
  - `shm_control_block` (`alignas(4096)`): Four `alignas(64)` atomics (`physical_tx_gate`, `physical_tx_ack`, `physical_rx_gate`, `physical_rx_ack`).
  - `shm_data_matrix` (`alignas(4096)`): `zero_copy_descriptor tx_slots[Capacity]` and `alignas(4096) zero_copy_descriptor rx_slots[Capacity]`.
- **Lifecycle**:
  - `explicit shm_arena_duplex(std::string_view prefix, bool primary, uint8_t* arena_base)` — Asserts `arena_base != nullptr` via `core::slab_anchor_assert`, opens `/<prefix>_ar_ctrl` and `/<prefix>_ar_data` (`O_CREAT | O_RDWR` + `ftruncate` + `memset` for `primary`; `O_RDWR` for joiner), `mmap`s both segments, and wires symmetric TX/RX pointers. Throws `std::runtime_error` on SHM/mmap failure.
  - `~shm_arena_duplex() noexcept` — Unmaps, closes FDs, and calls `shm_unlink` if `is_primary_`.
- **Egress**:
  - `template <typename OutboundConduit> SLAB_FORCE_INLINE void process_egress_burst(OutboundConduit& conduit) noexcept` — Checks `local_tx_cursor_ - cached_tx_ack_ >= Capacity` (refreshing `cached_tx_ack_` from `remote_tx_ack_->load(acquire)` only when full), pops up to `32` `core::tagged_pointer` items via `conduit.pop_batch(batch, burst)`, encodes `shm_offset = static_cast<uint32_t>(absolute_ptr - arena_base_ptr_)` and `sequence_number = batch[i].tag()`, then publishes `local_tx_cursor_` to `local_tx_gate_` (`memory_order_release`).

## 3. Integration & Constraints
- **Power-of-Two Capacity**: `Capacity` must be a power of 2; `MASK = Capacity - 1`.
- **Arena Offset Bounds**: `absolute_ptr - arena_base_ptr_` is cast to `uint32_t`, so the mapped arena must stay within 4 GiB of `arena_base`.
- **Header**: [`include/slabflux/io/shm_arena_duplex.hpp`](../../../include/slabflux/io/shm_arena_duplex.hpp)
- **Related Docs**: [shm_arena_duplex.md](shm_arena_duplex.md), [shm_arena_duplex_foundation.md](shm_arena_duplex_foundation.md), [foundation_shm_arena_duplex.md](foundation_shm_arena_duplex.md)
