# SlabFlux Core: Epoch Manager ([`slabflux/core/epoch_manager.hpp`](../../../include/slabflux/core/epoch_manager.hpp))

## 1. Architectural Overview
Protecting lock-free data structures with mutexes or per-object atomic reference counts (`std::shared_ptr`) serializes execution and causes cache-line ping-ponging across cores, while naive per-thread epoch arrays without cache-line padding suffer from false sharing. `slabflux::core::epoch_manager` is a zero-allocation Epoch-Based Reclamation (EBR) orchestrator in the `slabflux::core` namespace that coordinates safe memory reclamation across up to `MaxThreads` concurrent workers. Using cache-line-isolated per-thread `active_epoch` slots alongside a monotonically increasing `global_epoch_` counter—and complemented by the `epoch_guard` RAII scope helper—it allows upstream subsystems such as `public_tcp_gateway` and `tls_handshake_machine` to bracket critical sections with `epoch_guard` (or `enter()`/`leave()`) and query `get_safe_epoch()` to drive `ebr_reclamation_queue::scavenge()`.

## 2. Data Structures, Memory Layout & Alignment
- **`template <size_t MaxThreads = 64> class alignas(64) epoch_manager`**:
  - **`struct alignas(64) thread_state`**:
    - `std::atomic<uint64_t> active_epoch{0}`: Per-thread active epoch (`0` indicates the thread is quiescent / outside a critical section). Cache-line aligned (`alignas(64)`) to eliminate false sharing between worker threads.
  - **`std::array<thread_state, MaxThreads> threads_`**: Fixed-size table of cache-line-isolated thread slots.
  - **`alignas(64) std::atomic<uint64_t> global_epoch_{1}`**: Global epoch counter, initialized to `1` (reserving `0` as the inactive sentinel) and isolated on its own 64-byte cache line.
- **`template <size_t MaxThreads> struct epoch_guard`**:
  - `epoch_manager<MaxThreads>& manager`: Reference to the governing `epoch_manager`.
  - `size_t tid`: Thread slot index (`[0, MaxThreads)`).

## 3. Algorithms, Concurrency & Invariants
- **Critical Section Entry (`enter`)**: Loads `global_epoch_` with `std::memory_order_relaxed` and stores it into `threads_[thread_id].active_epoch` with `std::memory_order_release`.
- **Critical Section Exit (`leave`)**: Stores `0` into `threads_[thread_id].active_epoch` with `std::memory_order_release`, marking the thread quiescent.
- **Global Epoch Progression (`advance`)**: Atomically increments `global_epoch_` by `1` using `fetch_add(1, std::memory_order_acq_rel)`.
- **Safe Horizon Computation (`get_safe_epoch`)**:
  - Initializes `oldest_active` from `global_epoch_.load(std::memory_order_acquire)`.
  - Scans all `MaxThreads` entries in `threads_`, loading each `active_epoch` with `std::memory_order_acquire`.
  - Any non-zero `active` value smaller than `oldest_active` lowers `oldest_active`. The resulting value is the oldest epoch still potentially observed by any active thread; objects retired in epochs strictly less than this horizon can be safely reclaimed.
- **Current Epoch Query (`current_epoch`)**: Reads `global_epoch_` with `std::memory_order_relaxed`.
- **Precondition**: Callers must supply a valid `thread_id < MaxThreads`, as array indexing into `threads_` is unchecked.

## 4. Public API & Signatures
- `SLAB_FORCE_INLINE void enter(size_t thread_id) noexcept`
- `SLAB_FORCE_INLINE void leave(size_t thread_id) noexcept`
- `SLAB_HOT void advance() noexcept`
- `SLAB_HOT uint64_t get_safe_epoch() const noexcept`
- `SLAB_FORCE_INLINE uint64_t current_epoch() const noexcept`
- `epoch_guard<MaxThreads>`:
  - `SLAB_FORCE_INLINE epoch_guard(epoch_manager<MaxThreads>& m, size_t t) noexcept` — Calls `manager.enter(tid)`.
  - `SLAB_FORCE_INLINE ~epoch_guard() noexcept` — Calls `manager.leave(tid)`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
