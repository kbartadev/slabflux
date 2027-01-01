# Foundation: Hole Puncher ([`slabflux/core/hole_puncher.hpp`](../../../include/slabflux/core/hole_puncher.hpp))

## 1. Theoretical & Hardware Foundation
- **O(1) Power-of-Two Reorder Ring**: When sequenced events (`lsn`) arrive out of order, sorting or heap-based buffering incurs $O(\log N)$ overhead and dynamic allocation. A fixed-size power-of-two ring buffer (`WindowSize`, `MASK = WindowSize - 1`) maps any `lsn` directly to `ring_buffer_[lsn & MASK]` in $O(1)$ time with zero heap allocations.
- **Serial Number Arithmetic**: Computing `int64_t diff = static_cast<int64_t>(lsn - expected_lsn_)` handles 64-bit unsigned sequence wrap-around cleanly and bounds-checks incoming events against `[0, WindowSize)`.
- **Adaptive Jitter Recovery & Window Decay**: Under sustained packet loss or extreme reorder jitter (`peak_jitter_ > WindowSize * 9 / 10`), marking the oldest gaps as skipped (`tombstone`) prevents head-of-line deadlock and lets the window slide forward. Conversely, during stable low-jitter periods, `effective_window_` decays back toward 64.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/hole_puncher.hpp`](../../../include/slabflux/core/hole_puncher.hpp) (depends on `slabflux/core/hot_path_alignment.hpp`).
- **Verified Symbols & Invariants**:
  - `template<typename T, size_t WindowSize> class hole_puncher` in `namespace slabflux::core`.
  - `static_assert((WindowSize & (WindowSize - 1)) == 0, ...)`: Enforces power-of-two `WindowSize`.
  - Internal `struct slot { T data; bool occupied : 1; bool skipped : 1; }` stored in `std::array<slot, WindowSize> ring_buffer_{}`, tracked by `expected_lsn_`, `peak_jitter_`, and `effective_window_` (initialized to `64`).
  - `insert(uint64_t lsn, const T& data) noexcept`: Bounds-checks `diff`, expands `effective_window_` up to `WindowSize`, updates `peak_jitter_`, invokes `jitter_recovery_policy()`, and writes `ring_buffer_[lsn & MASK]`.
  - `mark_skipped(uint64_t lsn) noexcept`: Marks a slot within `[0, WindowSize)` as `occupied = true; skipped = true`.
  - `jitter_recovery_policy() noexcept`: If `peak_jitter_ > (WindowSize * 9 / 10)`, marks the oldest `max(WindowSize / 20, 1)` slots from `expected_lsn_` as skipped and resets `peak_jitter_ = 0`.
  - `decay_reorder_window() noexcept`: If `peak_jitter_ < (effective_window_ >> 2) && effective_window_ > 64`, decrements `effective_window_` (and `peak_jitter_` if `> 0`).
  - `has_ready() const noexcept`, `reset(uint64_t next_expected_lsn = 0) noexcept`, and `flush_ready(Func&& processor) noexcept` (drains contiguous `occupied` slots from `expected_lsn_`, invoking `processor(s.data, expected_lsn_)` for non-skipped slots).

## 3. References
1. **Clark, C., & McGeoch, C. C.** (1995). *The design and implementation of a wait-free ring buffer*. (Constant-time slotting algorithms).
2. **Varghese, G.** (2004). *Network Algorithmics*. (Fast timer and gap-resolution wheels).
