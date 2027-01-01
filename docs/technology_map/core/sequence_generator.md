# SlabFlux Core: Sequence Generator ([`sequence_generator.hpp`](../../../include/slabflux/core/sequence_generator.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Generating unique Logical Sequence Numbers (LSNs) under concurrent ingestion using mutex-protected counters serializes threads, while placing a bare `std::atomic<uint64_t>` adjacent to other hot fields causes cache-line false sharing across cores. Using unnecessarily strong memory orderings (such as `memory_order_seq_cst`) on simple monotonic increments also adds avoidable fence overhead.
- **What It Is For & Where It Fits:** `slabflux::core::sequence_generator` is a wait-free, cache-line-isolated (`alignas(64)`) 64-bit monotonic counter in `slabflux::core`. It issues gap-less sequence numbers via `fetch_add(1, std::memory_order_relaxed) + 1` in `next()` and exposes the published value via `current()` with `memory_order_acquire`. Engineers use it in multi-threaded ingestion pipelines whenever threads need fast, unique, monotonically increasing 64-bit sequence numbers.

## 1. Architectural Overview
`slabflux::core::sequence_generator` is a monotonic, thread-safe 64-bit sequence number generator used to issue unique Logical Sequence Numbers (LSNs). It isolates its atomic counter on a 64-byte cache line to prevent false sharing with adjacent data structures in multi-threaded ingestion pipelines.

## 2. Data Structures, Memory Layout & Alignment
```cpp
class alignas(64) sequence_generator {
public:
    ...
private:
    std::atomic<uint64_t> current_;
};
```

- **Cache-Line Isolation (`alignas(64)`)**: Aligns the entire `sequence_generator` object to a 64-byte boundary (`sizeof(sequence_generator) == 64` on 64-bit platforms), isolating `current_` from neighboring fields in memory.
- **`current_`**: `std::atomic<uint64_t>` storing the most recently issued sequence number (or the `initial` seed before the first `next()` call).

## 3. Algorithms, Concurrency & Invariants
- **Wait-Free Sequence Generation (`next()`)**:
  - Executes `current_.fetch_add(1, std::memory_order_relaxed) + 1`.
  - Because `fetch_add` returns the pre-increment value, adding `1` yields a strictly monotonic, gap-less sequence starting at `initial + 1` (e.g., `1, 2, 3, ...` when `initial == 0`).
  - Uses `std::memory_order_relaxed` since uniqueness and atomicity of the counter increment require no happens-before synchronization with other memory locations.
- **Acquire Read (`current()`)**:
  - Executes `current_.load(std::memory_order_acquire)` to observe the latest published sequence number.
- **Edge Cases**:
  - Unsigned 64-bit arithmetic wraps modulo $2^{64}$ on overflow.
  - All operations are `noexcept`.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    class alignas(64) sequence_generator {
    public:
        explicit sequence_generator(uint64_t initial = 0) noexcept;

        [[nodiscard]] inline uint64_t next() noexcept;
        [[nodiscard]] uint64_t current() const noexcept;
    };
}
```

- `sequence_generator(initial = 0)`: Initializes `current_` to `initial`. Marked `explicit` and `noexcept`.
- `next()`: Annotated `[[nodiscard]]` and `noexcept`. Atomically increments `current_` and returns the new sequence number (`previous + 1`).
- `current()`: Annotated `[[nodiscard]]` and `noexcept`. Atomically loads and returns the current counter value with `memory_order_acquire`.
