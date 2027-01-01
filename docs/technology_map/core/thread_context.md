# SlabFlux Core: Thread Context

**Header:** [`include/slabflux/core/thread_context.hpp`](../../../include/slabflux/core/thread_context.hpp)  
**Namespace:** `slabflux::core`

## 1. Architectural Overview
`thread_context.hpp` provides a zero-allocation, thread-local worker identity primitive for pinned worker threads that need fast, lock-free lane identification. Identifying the current worker lane via `std::this_thread::get_id()` hashes, OS syscalls, or shared thread-registry lookups adds overhead and potential lock or cache-line contention on every hot-path access.

By exposing a single `inline thread_local size_t worker_id` initialized to `0`, each OS thread maintains an independent `worker_id` without heap allocation, mutexes, atomic contention, or cross-thread cache-line invalidation. Upstream orchestrators such as `rss_orchestrator` assign `worker_id` at thread startup, and downstream sharded subsystems such as `tls_handshake_machine` read `worker_id` to index per-worker state without synchronization.

## 2. Data Structures & Memory Layout
- **`struct thread_context`**:
  - `static inline thread_local size_t worker_id{0}`: Per-thread `size_t` identifier stored in thread-local storage (TLS) and initialized to `0` upon thread creation.

## 3. Algorithms & Invariants
- **Thread Isolation**: Because `worker_id` is `thread_local`, reads and writes on one thread never contend with or invalidate cache lines on any other thread.
- **Zero Allocation**: Uses C++17 `inline thread_local` static initialization, requiring no dynamic memory allocation or registration lock.
- **Default State**: Unassigned threads observe `worker_id == 0`; thread startup routines must assign distinct IDs before relying on `worker_id` for sharded indexing.

## 4. Public API & Usage
```cpp
namespace slabflux::core {
    struct thread_context {
        static inline thread_local size_t worker_id{0};
    };
}
```

### Example
```cpp
slabflux::core::thread_context::worker_id = lane_index;
std::size_t current_lane = slabflux::core::thread_context::worker_id;
```

## 5. Headers & Related Docs
- Header: [`include/slabflux/core/thread_context.hpp`](../../../include/slabflux/core/thread_context.hpp)
