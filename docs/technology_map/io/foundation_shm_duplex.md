# Foundation: shm_duplex.hpp

**Header:** [`include/slabflux/io/shm_duplex.hpp`](../../../include/slabflux/io/shm_duplex.hpp)

## 1. Theoretical & Hardware Foundation

- **Dual-Ring Cross-Process SPSC Architecture:** Bidirectional IPC is decomposed into two independent Single-Producer Single-Consumer (SPSC) rings (`tx_slots` and `rx_slots`) backed by separate POSIX shared memory segments (`_ctrl` and `_data`). `shm_control_block` places `tx_tail`, `tx_head`, `rx_tail`, and `rx_head` on distinct 64-byte cache lines (`alignas(64)`) to eliminate false sharing between producer and consumer cores.
- **Acquire-Release Synchronization & Batched Visibility:** Producers and consumers maintain private cached copies of the peer's cursor (`local_tx_head_`, `local_rx_tail_`) and only issue `load(std::memory_order_acquire)` on the shared atomic when the local view appears full or empty. On egress, payloads are copied in 64-byte chunks via AVX-512 unaligned vector moves (`_mm512_storeu_si512` / `_mm512_loadu_si512`) with `std::memcpy` for trailing bytes, followed by `_mm_sfence()` and a single amortized `store(..., std::memory_order_release)` per burst (up to 32 slots).
- **Structural Pointer Hoisting:** At construction time, `is_primary` determines which ring is TX vs. RX and binds `remote_tx_head_`, `local_tx_tail_ptr_`, `local_tx_slots_`, `remote_rx_tail_`, `local_rx_head_ptr_`, and `local_rx_slots_`, removing role-based branches from the hot path.

## 2. Grounding in Codebase

- **Verified Header:** [`include/slabflux/io/shm_duplex.hpp`](../../../include/slabflux/io/shm_duplex.hpp) (namespace `slabflux::io`)
- **Verified Symbols & Invariants:**
  - `template <std::size_t Capacity = 512> class alignas(64) shm_duplex`: enforces power-of-two `Capacity` via `static_assert`, `SLOT_STRIDE = 2048`, `MASK = Capacity - 1`.
  - `shm_slot` (`alignas(64)`): wraps `transport::raw_tcp_frame frame` padded to `SLOT_STRIDE`.
  - `shm_control_block` (`alignas(4096)`): `alignas(64)` `std::atomic<std::size_t>` fields `tx_tail`, `tx_head`, `rx_tail`, `rx_head`.
  - `shm_data_matrix` (`alignas(4096)`): `tx_slots[Capacity]` and `alignas(4096) rx_slots[Capacity]`.
  - `process_egress_burst(OutboundConduit& egress_conduit, PoolType& pool)`: pops up to 32 items, writes fused 64-bit `(connection_id << 32) | payload_length` metadata, copies payload bytes, issues `_mm_sfence()`, calls `pool.release_batch(release_ptrs, pulled)`, and stores `local_tx_tail_` with `std::memory_order_release`.
  - `process_ingress_burst(InboundConduit& ingress_conduit)`: packs up to 32 `core::tagged_pointer::pack(static_cast<uint16_t>(src_idx), &source_slots[src_idx].frame)` entries (supporting optional `embed_symmetry` / `anchor_to_lightcone` via `if constexpr`), pushes via `ingress_conduit.push_batch`, and stores `local_rx_head_` with `std::memory_order_release`.

## 3. References

1. **Stevens, W. R., & Rago, S. A.** (2013). *Advanced Programming in the UNIX Environment*. (POSIX Shared Memory `shm_open` and `mmap` patterns).
2. **Mellor-Crummey, J. M.** (1991). *Concurrent Queue Operations*. (Cross-process lock-free synchronization).
