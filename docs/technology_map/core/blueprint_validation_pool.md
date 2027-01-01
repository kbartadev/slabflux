# Blueprint: Validation Pool

**Header:** [`include/slabflux/core/validation_pool.hpp`](../../../include/slabflux/core/validation_pool.hpp)

## 1. Architectural Role
Provides a zero-heap-allocation asynchronous worker pool (`slabflux::core::validation_pool`) for offloading validation tasks from the hot path. Tasks are stored in a preallocated power-of-2 ring (`local_task_pool`) and dispatched over per-worker `spsc_conduit` queues to pinned worker threads.

## 2. Core Components & API Quick-Reference
All symbols reside in `namespace slabflux::core`:

### `task`
- Fixed-size callable wrapper (`alignas(64) char storage_[128]`), requiring `sizeof(std::decay_t<F>) <= 128` and callable signature returning `bool`.
- `template <typename F> void assign(F&& func)` — destroys any previous capture, placement-news `DecayF`, and resets atomic `state_` to `0`.
- `void operator()(bool execute = true) noexcept` — invokes stored functor if `execute` is true, then publishes `STATE_READY (0x1) | STATE_RESULT (0x2)`.
- `bool poll_result(bool& out_result) const noexcept` — non-blocking acquire load of `state_`.

### `zero_alloc_future` & `submission_result`
- `zero_alloc_future`: move-only handle wrapping `task*` with `valid() const noexcept`, `bool get() const`, and `void wait() const` (spins on `poll_result` with `_mm_pause()`).
- `submission_result`: `{ zero_alloc_future future; task* task_ptr; }` with `get<I>()` and `std::tuple_size` / `std::tuple_element` specializations for structured bindings.

### `local_task_pool<size_t Capacity = 4096>`
- Power-of-2 ring of `alignas(64) task_node` (`task task_instance` at offset `0` enforced via `SLAB_ENFORCE_OFFSET`, plus `std::atomic<bool> valid{true}`).
- `alignas(64) std::atomic<uint64_t> occupancy_filter_[Capacity / 64]` tracks in-flight slots.
- `template<typename F> task_node* acquire(F&& func)` — advances `cursor_`, calls `detect_wrap_simd(idx)` (AVX-512 `_mm512_loadu_si512` / `_mm512_cmpeq_epi64_mask` check invoking `handle_critical_error` on wrap-around collision), marks active, and assigns `func`.
- `mark_active(uint32_t idx)` / `mark_finished(task* task_ptr)` — updates `occupancy_filter_`.

### `validation_pool`
- `static constexpr size_t MAX_WORKERS = 64;`
- `explicit validation_pool(size_t num_threads, int base_cpu_id, sf_node_ctx* ctx = nullptr)` — spawns `min(num_threads, 64)` threads; when `base_cpu_id >= 0`, pins each thread to `base_cpu_id + i` via `hardware_topology::pin_thread` and (if `ctx != nullptr`) calls `slabflux::rte::watcher_on_thread_ignition(*ctx, 4 + i)`.
- `template<typename F> submission_result submit(F&& func)` — acquires a `task_node`, claims a worker bit from `occupancy_mask_` via `hw::tzcnt_64` + CAS (falling back to round-robin `next_worker_`), and pushes `&node->task_instance` into `worker_queues_[worker_idx]` (`spsc_conduit<Task*, 1024>`) using `hw::spin_backoff`.
- `void invalidate(Task* task_ptr) noexcept` — sets `node->valid.store(false, std::memory_order_release)` so the worker skips execution while still completing the future.

## 3. Integration & Constraints
- **Fixed Capture Limit**: Task functors must be `<= 128` bytes and return `bool`.
- **Wrap-Around Safety**: `local_task_pool` (`Capacity = 4096`) triggers `handle_critical_error` if `cursor_` wraps onto an active slot.
- **SPSC Queue Assumption**: Each worker owns an `spsc_conduit<Task*, 1024>`; `submit()` uses `occupancy_mask_` CAS to avoid concurrent producers targeting the same worker queue simultaneously, though saturated fallback uses round-robin `next_worker_`.
- **ISA Requirement**: `detect_wrap_simd` directly uses AVX-512 intrinsics (`_mm512_loadu_si512`, `_mm512_cmpeq_epi64_mask`).
- **Headers & Sibling Docs**: [`validation_pool.hpp`](../../../include/slabflux/core/validation_pool.hpp), [`validation_pool.md`](./validation_pool.md), [`foundation_validation_pool.md`](./foundation_validation_pool.md).
