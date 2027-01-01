# Foundation: Orthogonal Manifold ([`slabflux/core/orthogonal_manifold.hpp`](../../../include/slabflux/core/orthogonal_manifold.hpp))

## 1. Theoretical & Hardware Foundation
- **2D Orthogonal Contention Dispersion**: Standard bounded MPMC queues funnel all producers and consumers through shared `head` and `tail` counters, causing Read-For-Ownership (RFO) cache-line bouncing under high core counts. `orthogonal_manifold` replaces the 1D ring with a 2D `ROWS x COLS` atomic pointer matrix where producers scan horizontally (row-major) and consumers scan vertically (column-major), minimizing same-line collisions.
- **Cache-Line Row Alignment**: Each row `CacheLineRow` is `alignas(CACHE_LINE_SIZE)` with `COLS = CACHE_LINE_SIZE / sizeof(std::atomic<T*>)` slots, fitting one row into a single cache line so horizontal producer scans stay within one cache line before advancing to the next row.
- **Thread-Local Entropy Seeding**: Each thread initializes its starting row (`tr_row`) or starting column (`tc_col`) from a xorshift-mixed `std::hash<std::thread::id>` seed (`thread_seed()`), dispersing concurrent threads across disjoint rows and columns without centralized coordination.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/orthogonal_manifold.hpp`](../../../include/slabflux/core/orthogonal_manifold.hpp) (depends on `slabflux/core/physical_layout.hpp` for `CACHE_LINE_SIZE`).
- **Verified Symbols & Invariants**:
  - `template <typename T, std::size_t CapacityLines = 128> class orthogonal_manifold` in `namespace slabflux::core` (non-copyable).
  - `COLS = CACHE_LINE_SIZE / sizeof(std::atomic<T*>)`, `ROWS = CapacityLines`.
  - `struct alignas(CACHE_LINE_SIZE) CacheLineRow { std::atomic<T*> slots[COLS]; ... }`, stored in `CacheLineRow matrix_[ROWS]`.
  - `static std::size_t thread_seed() noexcept`: Hashes `std::this_thread::get_id()` and applies xorshift mixing (`>> 12`, `<< 25`, `>> 27`).
  - `bool push(T* payload) noexcept`: Scans `COLS` horizontally on `tr_row` using `compare_exchange_strong(vacuum, payload, std::memory_order_release, std::memory_order_relaxed)`, advancing `tr_col` on success or `tr_row` on full row; returns `false` if all `ROWS` are full.
  - `T* pop() noexcept`: Scans `ROWS` vertically on `tc_col` using `load(std::memory_order_acquire)` followed by `compare_exchange_strong(plasma, nullptr, std::memory_order_acquire, std::memory_order_relaxed)`, advancing `tc_row` on success or `tc_col` on empty column; returns `nullptr` if all `COLS` are empty.

## 3. References
1. **Shavit, N., & Touitou, D.** (1995). *Elimination Trees and the Construction of Pools and Stacks*. Proceedings of the 7th annual ACM symposium on Parallel algorithms and architectures (SPAA).
2. **McKenney, P. E.** (2017). *Is Parallel Programming Hard, And, If So, What Can You Do About It?*. kernel.org. (Analysis of RFO cache invalidation penalties).
3. **Hendler, D., et al.** (2010). *Flat Combining and the Synchronization-Parallelism Tradeoff*. SPAA.
