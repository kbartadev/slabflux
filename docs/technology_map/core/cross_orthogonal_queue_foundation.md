# Foundation: Cross-Orthogonal Queue ([`slabflux/core/cross_orthogonal_queue.hpp`](../../../include/slabflux/core/cross_orthogonal_queue.hpp))

## 1. Theoretical & Hardware Foundation
Multi-Producer Multi-Consumer (MPMC) queues typically suffer from contention on shared head and tail counters. The cross-orthogonal grid replaces central indices with a 2D matrix of atomic pointers traversed along orthogonal axes:

- **Orthogonal Axis Traversal**: Producers scan horizontally (row-major) across cache-line-sized rows, maximizing spatial locality within a single L1 cache line before moving to the next row. Consumers scan vertically (column-major) across rows, intersecting each producer row at one cell per row and dispersing consumer contention across columns.
- **No CAS-Retry Loops on Collision**: Both `push()` and `pop()` avoid spinning on a single contested atomic slot. If `compare_exchange_strong` fails, the thread immediately advances to the next cell along its traversal axis, bounding the worst-case scan to `ROWS * COLS` steps.
- **Bipartite Pointer State Machine**: Each slot transitions strictly between `nullptr` (empty) and a non-null `T*` (occupied), without external sequence counters. Producers only CAS `nullptr -> T*` (`std::memory_order_release` on success), and consumers only CAS `T* -> nullptr` (`std::memory_order_acquire` on success).

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/cross_orthogonal_queue.hpp`](../../../include/slabflux/core/cross_orthogonal_queue.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::core::cross_orthogonal_queue<T, CapacityRows = 128>`:
    - `COLS = CACHE_LINE_SIZE / sizeof(std::atomic<T*>)`, `ROWS = CapacityRows`.
    - `struct alignas(CACHE_LINE_SIZE) cache_line_row`: holds `std::atomic<T*> slots[COLS]` initialized to `nullptr` (`std::memory_order_relaxed`); `cache_line_row grid_[ROWS]` isolates rows on separate cache lines.
    - `thread_seed()`: hashes `std::this_thread::get_id()` with bit-mixing shifts (`>> 12`, `<< 25`, `>> 27`).
    - `push(T* payload)`: uses `thread_local` `p_row` (`thread_seed() % ROWS`) and `p_col`; scans row-major using `compare_exchange_strong(expected_empty, payload, std::memory_order_release, std::memory_order_relaxed)`. Returns `false` when full.
    - `pop()`: uses `thread_local` `c_col` (`thread_seed() % COLS`) and `c_row`; scans column-major with `load(std::memory_order_acquire)` followed by `compare_exchange_strong(item, nullptr, std::memory_order_acquire, std::memory_order_relaxed)`. Returns `nullptr` when empty.

## 3. References
1. **Herlihy, M.** (1991). *Wait-free synchronization*. ACM Transactions on Programming Languages and Systems (TOPLAS).
2. **Kogan, A., & Petrank, E.** (2011). *Wait-Free Queues with Multiple Enqueuers and Dequeuers*. PPoPP.
