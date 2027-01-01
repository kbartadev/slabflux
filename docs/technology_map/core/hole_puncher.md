# SlabFlux Core: Hole Puncher ([`hole_puncher.hpp`](../../../include/slabflux/core/hole_puncher.hpp))

## 1. Architectural Overview
Network and multi-path ingress streams can deliver frames out of order or drop sequence numbers permanently; dynamic reorder queues introduce heap allocation jitter, while waiting indefinitely for a lost sequence number stalls the entire downstream consumer. In `slabflux::core`, `hole_puncher<T, WindowSize>` provides a deterministic, fixed-capacity circular reorder buffer (`std::array<slot, WindowSize>`) indexed by Log Sequence Number (LSN) with zero dynamic heap allocation under single-threaded or externally synchronized execution. Used by ingress connectors such as `nexus_connector` (`gap_engine_`), it quarantines out-of-order items in O(1) until contiguous LSNs are ready for `flush_ready`, supports explicit tombstoning (`mark_skipped`) to prevent timeline corruption in downstream reduction stages, and applies adaptive windowing and `jitter_recovery_policy` to prevent head-of-line stalls under sustained packet loss.

## 2. Data Structures, Memory Layout & Alignment
- **Template Parameters:** `template<typename T, size_t WindowSize>`
  - **Compile-Time Constraint:** `static_assert((WindowSize & (WindowSize - 1)) == 0, "WindowSize must be a power-of-2 for LSN wrap safety");`
  - `static constexpr size_t MASK = WindowSize - 1`
- **`struct slot`** (private nested type):
  - `T data`
  - `bool occupied : 1`
  - `bool skipped : 1`
- **State Fields:**
  - `std::array<slot, WindowSize> ring_buffer_{}`: Fixed-size power-of-2 reorder ring.
  - `uint64_t expected_lsn_{0}`: Next contiguous LSN required to advance the consumer horizon.
  - `uint64_t peak_jitter_{0}`: Maximum observed LSN offset (`diff`) used to drive adaptive windowing and congestion recovery.
  - `size_t effective_window_{64}`: Adaptive starting reorder depth.

## 3. Algorithms, Concurrency & Invariants
- **O(1) Indexed Insertion (`insert`):**
  - Uses signed serial-number arithmetic `int64_t diff = static_cast<int64_t>(lsn - expected_lsn_)` to handle 64-bit wrap-around safely.
  - Rejects out-of-bounds LSNs (`diff < 0 || diff >= static_cast<int64_t>(WindowSize)`, marked `[[unlikely]]`) by returning `false`.
  - **Dynamic Reorder Window Expansion:** If `diff >= static_cast<int64_t>(effective_window_)` (`SL_EXPECT_FALSE`), expands `effective_window_` to `min((diff + 1) * 2, WindowSize)`.
  - Updates `peak_jitter_` if `static_cast<uint64_t>(diff) > peak_jitter_`.
  - Invokes `jitter_recovery_policy()` before writing `data`, `occupied = true`, `skipped = false` into `ring_buffer_[lsn & MASK]`.
- **Tombstoning (`mark_skipped`):**
  - Validates `0 <= diff < WindowSize`, then marks `ring_buffer_[lsn & MASK]` with `occupied = true` and `skipped = true` so the consumer can advance past permanently lost LSNs without stalling.
- **Jitter Recovery Policy (`jitter_recovery_policy`):**
  - Triggers when `SL_EXPECT_FALSE(peak_jitter_ > (WindowSize * 9 / 10))`.
  - Skips the oldest 5% of the window (`skip_count = max(WindowSize / 20, size_t{1})`) starting at `expected_lsn_`, then resets `peak_jitter_ = 0`.
- **Window Decay (`decay_reorder_window`):**
  - Called during `flush_ready` for each non-skipped item. If `SL_EXPECT_FALSE(peak_jitter_ < (effective_window_ >> 2) && effective_window_ > 64)`, decrements `effective_window_` by `1` (and `peak_jitter_` by `1` if `> 0`).
- **Continuous Prefix Handoff (`flush_ready`):**
  - Loops while `ring_buffer_[expected_lsn_ & MASK].occupied` is `true`.
  - If `!s.skipped`, invokes `processor(s.data, expected_lsn_)` and `decay_reorder_window()`.
  - Clears `s.occupied = false` and increments `expected_lsn_++`.

## 4. Public API & Signatures
- `template<typename T, size_t WindowSize> class hole_puncher`
  - `inline bool insert(uint64_t lsn, const T& data) noexcept` — Inserts an item at `lsn & MASK`; returns `false` if outside `[expected_lsn_, expected_lsn_ + WindowSize)`.
  - `inline void mark_skipped(uint64_t lsn) noexcept` — Marks an LSN slot as a skipped tombstone.
  - `inline void jitter_recovery_policy() noexcept` — Tombstones the oldest 5% of slots when `peak_jitter_` exceeds 90% of `WindowSize`.
  - `inline void decay_reorder_window() noexcept` — Gradually shrinks `effective_window_` toward `64` during low-jitter periods.
  - `inline bool has_ready() const noexcept` — Returns `true` if `expected_lsn_` is currently occupied.
  - `inline void reset(uint64_t next_expected_lsn = 0) noexcept` — Clears `occupied` and `skipped` flags across all slots and sets `expected_lsn_`.
  - `template<typename Func> inline void flush_ready(Func&& processor) noexcept` — Drains all contiguous occupied slots starting from `expected_lsn_`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
