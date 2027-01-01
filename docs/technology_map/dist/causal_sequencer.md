# SlabFlux Dist: Causal Sequencer ([`causal_sequencer.hpp`](../../../include/slabflux/dist/causal_sequencer.hpp))

## 1. Architectural Overview
Namespace: `slabflux::dist`

In a multi-node, peer-to-peer execution matrix, network jitter, multi-path routing, and switch congestion cause packets to arrive out of order. Naive reordering queues built on `std::map`, priority heaps, or linked lists incur dynamic heap allocations, pointer-chasing cache misses, and linear scans to locate contiguous ready sequences.

`causal_sequencer` restores strict Logical Sequence Number (LSN) ordering on a single-threaded consumer path without allocator overhead by pairing a fixed-size, zero-allocation 2048-slot ring window with a 64-byte cache-line-aligned 2048-bit presence bitmask (`presence_masks_`). Upstream network ingress pushes out-of-order `network_packet*` pointers via `push_and_align()`, and downstream execution consumers drain contiguous LSN runs in O(1) per 64-bit word via `poll_ready()` or `poll_batch()` using `__builtin_ctzll`, ensuring every node evaluates events in strict LSN order.

## 2. Data Structures, Memory Layout & Alignment
- **`struct network_packet`**
  - `uint64_t lsn{0}` — Logical Sequence Number of the packet.
- **`class causal_sequencer`**
  - Constants:
    - `static constexpr size_t WINDOW_SIZE = 2048`
    - `static constexpr size_t MASK = WINDOW_SIZE - 1` (`2047`)
    - `static constexpr size_t BITMASK_COUNT = WINDOW_SIZE / 64` (`32` 64-bit words)
  - Fields:
    - `alignas(64) std::array<network_packet*, WINDOW_SIZE> slots_{}` — Cache-line-aligned ring buffer of buffered out-of-order packet pointers.
    - `alignas(64) std::array<uint64_t, BITMASK_COUNT> presence_masks_{}` — Cache-line-aligned 2048-bit presence bitmask (32 × `uint64_t`) tracking occupied slots without touching `slots_`.
    - `uint64_t next_expected_lsn_{0}` — Next contiguous LSN expected by the consumer.

## 3. Algorithms, Concurrency & Invariants
- **Single-Threaded / External Synchronization:** `causal_sequencer` uses non-atomic `slots_`, `presence_masks_`, and `next_expected_lsn_`; callers must invoke its methods from a single consumer/ordering thread or synchronize externally.
- **Direct Fast-Path (`push_and_align`):**
  - If `p->lsn == next_expected_lsn_` (hinted via `SL_EXPECT_TRUE`), `next_expected_lsn_` is incremented and `p` is returned immediately without buffering.
  - If `lsn > next_expected_lsn_` and `lsn < next_expected_lsn_ + WINDOW_SIZE`, `p` is stored at `slots_[lsn & MASK]` and bit `idx % 64` of `presence_masks_[idx / 64]` is set; returns `nullptr`.
  - Duplicate, stale (`lsn < next_expected_lsn_`), or out-of-window (`lsn >= next_expected_lsn_ + WINDOW_SIZE`) packets are ignored and return `nullptr`.
- **Single-Item Drain (`poll_ready`):**
  - Checks bit `next_expected_lsn_ & MASK` in `presence_masks_` before accessing `slots_`. If set, clears the slot and bit, increments `next_expected_lsn_`, and returns the packet; otherwise returns `nullptr`.
- **Vectorized Horizon Batching (`poll_batch`):**
  - Scans `presence_masks_[mask_idx] >> bit_idx` using `__builtin_ctzll(~current_mask)` to determine the exact run length of contiguous present LSNs in O(1) per 64-bit word.
  - Copies up to `std::min(contiguous, max_count - count)` pointers into `out_batch`, clears the corresponding `slots_` and bitmask range, and advances `next_expected_lsn_` by `to_fetch`.

## 4. Public API & Signatures
- `struct network_packet { uint64_t lsn{0}; };`
- `causal_sequencer() noexcept` — Zero-initializes `slots_` to `nullptr` and `presence_masks_` to `0`.
- `SLAB_FORCE_INLINE network_packet* push_and_align(network_packet* p) noexcept`
- `SLAB_FORCE_INLINE network_packet* poll_ready() noexcept`
- `SLAB_FORCE_INLINE size_t poll_batch(network_packet** out_batch, size_t max_count) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
