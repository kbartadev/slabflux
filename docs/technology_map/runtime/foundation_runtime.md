# Foundation: Runtime Orchestrator

**Header:** [`include/slabflux/runtime/node_runtime.hpp`](../../../include/slabflux/runtime/node_runtime.hpp)

## 1. Theoretical & Hardware Foundation
Deterministic event-processing nodes avoid OS scheduler preemption, context-switch latency, and kernel-mediated blocking by pinning a dedicated execution thread to a physical CPU core and running a tight, non-blocking poll loop over statically bound I/O conduits.

- **Core Pinning & Priority:** Binding the runtime thread to a single core (`pthread_setaffinity_np` on POSIX; `SetThreadAffinityMask` + `THREAD_PRIORITY_TIME_CRITICAL` on Windows) keeps hot state resident in private L1/L2 caches and eliminates cross-core migration.
- **Compile-Time Topology Expansion:** Storing conduit-sink bindings in a `std::tuple<Bindings...>` and expanding them with `std::apply` and a C++17 fold expression unrolls the poll sequence at compile time, avoiding virtual dispatch, dynamic containers, and loop-index overhead.
- **Cache-Line Isolation:** Aligning `node_runtime` and its atomic `is_running_` flag to 64-byte boundaries prevents false sharing with adjacent memory.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/runtime/node_runtime.hpp`](../../../include/slabflux/runtime/node_runtime.hpp)
- **Namespace:** `slabflux::runtime`
- **Verified Symbols & Behavior:**
  - `pin_thread_to_core(int core_id)`: Pins the calling thread via `SetThreadAffinityMask` / `SetThreadPriority` on Windows or `CPU_ZERO` / `CPU_SET` / `pthread_setaffinity_np` on POSIX.
  - `template <typename ConduitType, typename SinkType> struct conduit_binding`: Pairs `ConduitType& conduit`, `SinkType& sink`, and an optional `void (*on_dead)(ConduitType&) = nullptr` callback; constructed via `bind_conduit(C& c, S& s)`.
  - `template <typename DomainType, typename... Bindings> class alignas(64) node_runtime`:
    - Stores `DomainType& domain_`, `std::tuple<Bindings...> bindings_`, and `alignas(64) std::atomic<bool> is_running_{false}`.
    - `run(int core_id = -1)`: Optionally pins to `core_id`, sets `is_running_.store(true, std::memory_order_release)`, and spins while `is_running_.load(std::memory_order_acquire)` invoking `poll_single(binding)` across `bindings_` via `std::apply`.
    - `stop()`: Sets `is_running_.store(false, std::memory_order_release)`.
    - `poll_single(Binding& b)`: If `b.conduit.is_alive()`, calls `b.conduit.poll_rx(domain_, b.sink)` followed by `b.conduit.poll_tx()`; otherwise invokes `b.on_dead(b.conduit)` once and clears `b.on_dead` to `nullptr`.

## 3. References
1. **Levin, M., & Schiper, N.** (2015). *Bypassing the kernel for high-frequency trading*.
