# Foundation: Validation Pool

**Header:** [`include/slabflux/core/validation_pool.hpp`](../../../include/slabflux/core/validation_pool.hpp)

## 1. Theoretical & Hardware Foundation

`validation_pool` executes asynchronous validation tasks without heap allocations (`std::packaged_task` / `std::future` replacements) by combining a pre-allocated task ring, lock-free SPSC worker queues, and a bitmask availability directory:

1. **Zero-Allocation Task & Future (`task`, `zero_alloc_future`)**:
   - `task` stores type-erased callables in an inline `alignas(64) char storage_[128]` buffer and publishes completion via a release/acquire `std::atomic<uint8_t> state_` (`STATE_READY = 0x1`, `STATE_RESULT = 0x2`).
   - `zero_alloc_future` polls `task::poll_result()` with `_mm_pause()` spin-waits.
2. **Pre-Allocated Task Matrix (`local_task_pool<Capacity>`)**:
   - Allocates `Capacity` (default `4096`, power of 2) `alignas(64)` `task_node` slots and tracks in-flight slots with an `occupancy_filter_[Capacity / 64]` bitset.
   - `detect_wrap_simd()` uses AVX-512 (`_mm512_loadu_si512` and `_mm512_cmpeq_epi64_mask`) to scan 8 occupancy qwords at once before checking the target bit for wrap-around overwrite.
3. **Bitmask Worker Dispatch (`validation_pool`)**:
   - Up to `MAX_WORKERS = 64` worker threads each own a dedicated `spsc_conduit<Task*, 1024>`.
   - Producers claim an available worker via a CAS loop on `alignas(64) std::atomic<uint64_t> occupancy_mask_` using `hw::tzcnt_64(mask)`, falling back to round-robin `next_worker_` if all bits are cleared. Workers restore their bit with `fetch_or` upon task completion and support cooperative cancellation via `task_node::valid` (`invalidate()`).

## 2. Grounding in Codebase

- [`include/slabflux/core/validation_pool.hpp`](../../../include/slabflux/core/validation_pool.hpp):
  - `slabflux::core::task`: Fixed-size (`128`-byte) callable wrapper with `assign()`, `operator()(bool execute = true)`, and `poll_result(bool&)`.
  - `slabflux::core::zero_alloc_future`: Move-only handle with `valid()`, `get()`, and `wait()`.
  - `slabflux::core::submission_result`: Structured-binding return type (`std::tuple_size` / `std::tuple_element` specializations) holding `zero_alloc_future` and `task*`.
  - `slabflux::core::local_task_pool<Capacity = 4096>`: Ring of `task_node` (`SLAB_ENFORCE_OFFSET(task_instance, 0, task_node)`), `occupancy_filter_`, `acquire()`, `mark_active()`, `mark_finished()`, and `detect_wrap_simd()`.
  - `slabflux::core::validation_pool`: Manages up to `MAX_WORKERS = 64` threads (pinned via `hardware_topology::pin_thread`), `worker_queues_[MAX_WORKERS]`, `occupancy_mask_`, `submit()`, and `invalidate()`.

## 3. References

1. Fraser, Keir. "Practical Lock-Freedom", University of Cambridge Computer Laboratory, 2004.
