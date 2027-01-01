# SlabFlux Compute: Timing Invariant Observer ([`timing_invariant.hpp`](../../../include/slabflux/compute/timing_invariant.hpp))

## 1. Architectural Overview
Exposing live compute state to background management or telemetry threads with `std::mutex` or `std::shared_mutex` introduces lock contention, priority inversion, and cache-line bouncing on the compute hot path, while naive unlocked reads risk torn snapshots when a writer updates multi-word structures concurrently.

In `slabflux::compute`, `sovereign_observer<T>` implements a single-writer, multi-reader Sequence Lock (SeqLock) for non-intrusive, cross-plane state observation. Compute threads publish POD state via `update()` without stalling, while Management or Platform observer threads perform wait-free optimistic reads of consistent snapshots via `try_read()`. Both `seq_` and `data_` are isolated onto separate 64-byte cache lines (`alignas(64)`) to eliminate false sharing and MESI Read-For-Ownership (RFO) cache-line ping-ponging, and both `update()` and `try_read()` are `SLAB_HOT` and `noexcept`, using `__builtin_memcpy` to enable compiler-vectorized transfers.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename T> class alignas(64) sovereign_observer`
- **Compile-Time Constraint:**
  `static_assert(std::is_trivially_copyable_v<T>, "Violation: Observer data must be POD");`
- **Cache-Line-Isolated Members:**
  - `alignas(64) std::atomic<uint64_t> seq_{ 0 };` — Monotonic sequence counter (even = stable, odd = write in progress).
  - `alignas(64) T data_;` — Observed payload placed on its own 64-byte cache line.

## 3. Algorithms, Concurrency & Invariants
- **Writer Protocol (`update(const T& new_data)` — Single Writer):**
  1. Loads `s = seq_.load(std::memory_order_relaxed)`.
  2. Transitions `seq_` from even to odd: `seq_.store(s + 1, std::memory_order_release)`.
  3. Copies `new_data` into `data_` via `__builtin_memcpy(&data_, &new_data, sizeof(T))`.
  4. Transitions `seq_` from odd to even: `seq_.store(s + 2, std::memory_order_release)`.
- **Reader Protocol (`try_read(T& output)` — Wait-Free Optimistic Read):**
  1. Issues `_mm_prefetch(reinterpret_cast<const char*>(&data_), _MM_HINT_T0)` to bring `data_` into L1 before checking the sequence counter.
  2. Loads `s1 = seq_.load(std::memory_order_acquire)`.
  3. If `SL_EXPECT_FALSE(s1 & 1)`, returns `false` immediately (writer is currently active).
  4. Copies `data_` into `output` via `__builtin_memcpy(&output, &data_, sizeof(T))`.
  5. Loads `s2 = seq_.load(std::memory_order_acquire)`.
  6. Returns `s1 == s2`; if `false`, a concurrent write occurred during the copy and the caller must discard `output` and retry if needed.
- **Concurrency:** Single-writer, multi-reader (SWMR) wait-free optimistic synchronization.

## 4. Public API & Signatures

```cpp
namespace slabflux::compute {

    template<typename T>
    class alignas(64) sovereign_observer {
    public:
        SLAB_HOT void update(const T& new_data) noexcept;
        SLAB_HOT bool try_read(T& output) const noexcept;
    };

} // namespace slabflux::compute
```

- `update(const T& new_data) noexcept`: Zero-stall writer update.
- `try_read(T& output) const noexcept`: Wait-free optimistic read; returns `true` iff `output` holds a tear-free snapshot.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
