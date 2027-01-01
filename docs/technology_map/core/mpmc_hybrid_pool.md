# SlabFlux Core: MPMC Hybrid Pool ([`slabflux/core/mpmc_hybrid_pool.hpp`](../../../include/slabflux/core/mpmc_hybrid_pool.hpp))

## 1. Architectural Overview
A single global lock-free stack or freelist under MPMC traffic suffers severe CAS retry loops and MESI cache-line bouncing (RFO stalls) on the shared head pointer, degrading throughput as core count scales.

In `slabflux::core`, `mpmc_hybrid_pool<T, Capacity, Shards>` provides a hardware-affine, sharded Multi-Producer Multi-Consumer object pool designed to eliminate cache-line bouncing on high-concurrency hotspots such as TLS handshake state management, where multiple worker threads frequently acquire and release fixed-size objects. It operates with zero dynamic allocation over an inline fixed-size `T memory_matrix_[Capacity]` pre-allocated at construction, partitioning object pointers across `Shards` cache-line-aligned LIFO stacks to isolate core contention. Both producers and consumers are affinity-aware, starting their probe at `core::thread_context::worker_id % Shards` to prefer core-local shards and keep memory hot in local cache before falling back across the remaining shards.

## 2. Data Structures, Memory Layout & Alignment
- **Template Parameters:** `template <typename T, std::size_t Capacity, std::size_t Shards = 8>`
  - **Compile-Time Constraint:** `static_assert((Capacity % Shards) == 0, "Capacity must be divisible by Shards to ensure structural symmetry.");`
  - `static constexpr std::size_t SHARD_SIZE = Capacity / Shards;`
- **`class alignas(CACHE_LINE_SIZE) mpmc_hybrid_pool`**:
  - **`struct alignas(CACHE_LINE_SIZE) shard`** (private nested type):
    - `std::atomic<int32_t> top{static_cast<int32_t>(SHARD_SIZE - 1)}`: Signed atomic stack-top index (`-1` signals an empty/vacuumed shard).
    - `T* storage[SHARD_SIZE]`: Array of pointers to pre-allocated slots.
  - `shard shards_[Shards]`: Cache-line-isolated array of sharded stacks.
  - `T memory_matrix_[Capacity]`: Contiguous inline backing storage for all `Capacity` objects.

## 3. Algorithms, Concurrency & Invariants
- **Initialization (`mpmc_hybrid_pool()`):** Distributes `&memory_matrix_[i]` evenly into `shards_[i / SHARD_SIZE].storage[i % SHARD_SIZE]`, with every shard's `top` initialized to `SHARD_SIZE - 1`.
- **Acquisition (`make_raw`):**
  - Computes `start_shard = core::thread_context::worker_id % Shards`.
  - Probes up to `Shards` shards circularly (`(start_shard + i) % Shards`).
  - Loads `current = s.top.load(std::memory_order_relaxed)` and loops while `current >= 0`, attempting `s.top.compare_exchange_weak(current, current - 1, std::memory_order_acquire, std::memory_order_relaxed)`.
  - On success, returns `s.storage[current]`. If all shards are empty (`current < 0`), returns `nullptr` (global exhaustion).
- **Reclamation (`release`):**
  - Returns immediately if `SL_EXPECT_FALSE(ptr == nullptr)`.
  - Computes `target_shard = core::thread_context::worker_id % Shards` and probes up to `Shards` shards circularly.
  - Loads `current = s.top.load(std::memory_order_relaxed)` and loops while `current < static_cast<int32_t>(SHARD_SIZE - 1)`, attempting `s.top.compare_exchange_weak(current, current + 1, std::memory_order_release, std::memory_order_relaxed)`.
  - On success, stores `s.storage[current + 1] = ptr` and returns.

## 4. Public API & Signatures
- `template <typename T, std::size_t Capacity, std::size_t Shards = 8> class alignas(CACHE_LINE_SIZE) mpmc_hybrid_pool`:
  - `mpmc_hybrid_pool() noexcept` — Populates all `Shards` stacks with pointers into `memory_matrix_`.
  - `SLAB_FORCE_INLINE T* make_raw() noexcept` — Acquires a `T*` from the affinity shard (or fallback shards), or returns `nullptr` on exhaustion.
  - `SLAB_FORCE_INLINE void release(T* ptr) noexcept` — Returns a `T*` back to the affinity shard (or fallback shards); ignores `nullptr`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/thread_context.hpp`](../../../include/slabflux/core/thread_context.hpp)
