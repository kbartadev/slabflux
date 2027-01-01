# SlabFlux Net: Retransmission Buffer ([`slabflux/net/retransmission_buffer.hpp`](../../../include/slabflux/net/retransmission_buffer.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Unreliable multicast and custom UDP transports drop packets, requiring the sender to retain recent frames for NACK-driven recovery. Storing history in standard containers (`std::deque`, `std::map`, or mutex-protected ring buffers) introduces heap allocation jitter, pointer-chasing cache misses, and writer/reader lock contention during NACK storms, while naive lock-free arrays without per-slot sequence validation risk torn reads when a writer overwrites an evicted slot.
- **What It Is For & Where It Fits:** `retransmission_buffer` is a fixed-size, power-of-two circular sliding-window cache with per-slot seqlock validation (`published_lsn`), monotonic overwrite protection, and software-prefetched burst extraction (`extract_burst`). It is instantiated in `rte::environment` (alongside `state_streamer`) to archive outbound `WireFrame` records for $O(1)$ lock-free NACK lookup and recovery. Use it whenever a low-latency publisher needs zero-allocation, seqlock-safe frame retention for UDP/multicast retransmission.

## 1. Architectural Overview
- **Namespace:** `slabflux::net`
- **Role in SlabFlux:** In unreliable multicast or custom UDP deployments, packet drops are inevitable. `retransmission_buffer` serves as an $O(1)$ sliding-window LSN frame cache designed to archive recent outbound frames dynamically and fulfill NACK (Negative Acknowledgment) recovery requests without dynamic memory allocation or garbage collection.
- **Execution & Concurrency Model:** Fixed-size circular ring (`slots_[WindowSize]`) supporting lock-free single-writer `insert()` and concurrent NACK readers via a per-slot seqlock protocol (`published_lsn`). Zero heap allocations after construction.

## 2. Data Structures, Memory Layout & Alignment
### `template<typename FrameType, size_t WindowSize> class retransmission_buffer`
- **Compile-Time Constraints:**
  - `static_assert((WindowSize & (WindowSize - 1)) == 0, "LSN wrap-around safety requires Power-of-Two WindowSize to ensure index continuity at 2^64 boundary");`
- **Constants:**
  - `static constexpr size_t MASK = WindowSize - 1;`
  - `static constexpr uint64_t BUSY_SENTINEL = 0xFFFFFFFFFFFFFFFE;`
- **Nested `struct retrans_slot`:**
  - `FrameType frame` — Stored payload frame (requires `frame.sequence_id`).
  - `std::atomic<uint64_t> published_lsn{0xFFFFFFFFFFFFFFFF}` — Seqlock-style published sequence version (`0xFFFFFFFFFFFFFFFF` denotes empty/uninitialized; `BUSY_SENTINEL` denotes write in progress).
  - `alignas(64) uint64_t last_sent_tsc{0}` — Cache-line-isolated TSC timestamp metadata for NACK rate-limiting / tracking.
- **Storage:**
  - `alignas(64) retrans_slot slots_[WindowSize]` — Cache-line-aligned fixed circular array.

## 3. Algorithms, Concurrency & Invariants
- **Garbage-Collection-Free Eviction:** Slots are indexed via `lsn & MASK`. As new outbound frames are inserted, older frames at the same modulo index are overwritten in place.
- **Monotonicity Guard (`insert`):** Before overwriting `slots_[frame.sequence_id & MASK]`, `insert()` loads `published_lsn` with `memory_order_relaxed`. If `frame.sequence_id < existing` and `existing != 0xFFFFFFFFFFFFFFFF`, the write is skipped (`SL_EXPECT_FALSE`) so recovery/backfill paths cannot clobber newer frames.
- **Seqlock Write Protocol (`insert`):**
  1. Stores `BUSY_SENTINEL` into `published_lsn` with `memory_order_relaxed`, followed by `std::atomic_thread_fence(std::memory_order_release)`.
  2. Copies `slot.frame = frame`.
  3. Publishes `frame.sequence_id` via `slot.published_lsn.store(frame.sequence_id, std::memory_order_release)`.
- **Seqlock Read Protocol (`get`):**
  1. Loads `v1 = slot.published_lsn.load(std::memory_order_acquire)`.
  2. If `v1 == lsn` (`[[likely]]`), captures `&slot.frame`, issues `std::atomic_thread_fence(std::memory_order_acquire)` to order payload reads before validation, and re-loads `v2 = slot.published_lsn.load(std::memory_order_acquire)`.
  3. Returns `&slot.frame` if `SL_EXPECT_TRUE(v1 == v2)`, otherwise `nullptr` (evicted or torn).
- **Software-Pipelined Burst Extraction (`extract_burst`):** Iterates over `missing_lsns[0..count-1]`, issuing `_mm_prefetch(..., _MM_HINT_T0)` two iterations ahead (`i + 2 < count`) to hide memory latency during NACK storms, and collects pointers whose `published_lsn.load(std::memory_order_acquire) == missing_lsns[i]`.

## 4. Public API & Signatures
- `retransmission_buffer() noexcept` — Default constructor; initializes slots via member initializers.
- `uint64_t& last_sent(uint64_t lsn) noexcept` — Returns mutable reference to `last_sent_tsc` for `slots_[lsn & MASK]`.
- `inline void insert(const FrameType& frame) noexcept` — Inserts `frame` into the sliding window with monotonicity guard and seqlock publication.
- `inline const FrameType* get(uint64_t lsn) const noexcept` — Returns pointer to the cached frame if `lsn` is still resident and stable, or `nullptr` if evicted/busy.
- `SLAB_FORCE_INLINE size_t extract_burst(const uint64_t* missing_lsns, size_t count, const FrameType** out_frames) const noexcept` — Bulk-extracts pointers for `missing_lsns` into `out_frames`; returns the number of frames found.

## 5. Internal Dependencies
- [`slabflux/mesh/causal_mesh.hpp`](../../../include/slabflux/mesh/causal_mesh.hpp)
- [`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
