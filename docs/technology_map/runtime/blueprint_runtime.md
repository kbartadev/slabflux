# Blueprint: Runtime Orchestrator

**Header:** [`include/slabflux/runtime/node_runtime.hpp`](../../../include/slabflux/runtime/node_runtime.hpp)

## 1. Architectural Role
`node_runtime.hpp` provides the core single-thread polling runtime in `slabflux::runtime`. It binds physical conduits to logical sinks at compile time, optionally pins the execution thread to a dedicated CPU core, and drives a tight non-blocking RX/TX poll loop without OS-level blocking.

## 2. Core Components & API Quick-Reference
- **`inline bool pin_thread_to_core(int core_id) noexcept`**:
  - On Windows: pins the current thread via `SetThreadAffinityMask` and sets `THREAD_PRIORITY_TIME_CRITICAL`.
  - On POSIX: pins `pthread_self()` via `pthread_setaffinity_np` with `cpu_set_t`.
- **`template <typename ConduitType, typename SinkType> struct conduit_binding`**:
  - `ConduitType& conduit`
  - `SinkType& sink`
  - `void (*on_dead)(ConduitType&) = nullptr` — Optional one-shot callback invoked when `conduit.is_alive()` returns `false`.
  - Helper: `template <typename C, typename S> conduit_binding<C, S> bind_conduit(C& c, S& s)`.
- **`template <typename DomainType, typename... Bindings> class alignas(64) node_runtime`**:
  - `node_runtime(DomainType& domain, Bindings... binds)` — Stores `domain_` reference and `std::tuple<Bindings...> bindings_`.
  - `void run(int core_id = -1) noexcept` — If `core_id >= 0`, calls `pin_thread_to_core(core_id)` (logs warning to `std::cerr` on failure). Sets `is_running_` (`alignas(64) std::atomic<bool>`) to `true` and loops until `stop()`, expanding `bindings_` at compile time via `std::apply` fold expression to call `poll_single(binding)`.
  - `void stop() noexcept` — Stores `false` (`memory_order_release`) to `is_running_`.
  - `poll_single(Binding& b)` (private, `SLAB_FORCE_INLINE`):
    - If `b.conduit.is_alive()`: calls `b.conduit.poll_rx(domain_, b.sink)` then `b.conduit.poll_tx()`.
    - Else if `b.on_dead != nullptr`: invokes `b.on_dead(b.conduit)` and clears `b.on_dead = nullptr`.

## 3. Integration & Constraints
- **Busy-Wait Poll Loop:** `node_runtime::run()` executes a continuous `while (is_running_.load(std::memory_order_acquire))` spin loop with zero sleeps or blocking syscalls; `stop()` must be called from another thread or signal handler to exit.
- **Conduit Concept Requirements:** Each `ConduitType` must provide `is_alive()`, `poll_rx(DomainType&, SinkType&)`, and `poll_tx()`.
- **Alignment:** `node_runtime` and its `is_running_` flag are `alignas(64)` to avoid false sharing with external shutdown writers.
- **Related Files:**
  - Header: [`include/slabflux/runtime/node_runtime.hpp`](../../../include/slabflux/runtime/node_runtime.hpp)
  - Sibling & Foundation Docs: [`runtime.md`](runtime.md), [`foundation_runtime.md`](foundation_runtime.md), [`runtime.index.md`](runtime.index.md)
