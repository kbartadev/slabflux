# Foundation: Runtime Engine ([`slabflux/runtime/node_runtime.hpp`](../../../include/slabflux/runtime/node_runtime.hpp))

## 1. Architectural Overview
Standard event-driven frameworks rely on OS scheduler wakeups (`epoll`/`select`), virtual dispatch (`std::function` or interface pointers), dynamic container iteration, and per-event heap allocations, introducing context-switch jitter, indirect branch mispredictions, cache-line bouncing (false sharing on shared run flags), and allocator latency that break deterministic sub-microsecond execution.

To eliminate these overheads, `slabflux::runtime` (`node_runtime` and `pin_thread_to_core`) serves as the core execution engine and thread-to-core affinity layer of a SlabFlux node. It binds a pre-allocated `runtime_domain_base` memory domain (`slabflux/core/runtime_domain.hpp`) to a compile-time tuple of `conduit_binding` pairs (ingress/egress conduits paired with downstream sinks), pins the worker thread to a dedicated CPU core, and runs a zero-allocation, non-blocking busy-poll event loop with cache-line-isolated stop signaling and no OS scheduler preemption or dynamic dispatch. Engineers use `node_runtime` as the top-level event driver for every dedicated SlabFlux worker thread.

## 2. Data Structures & Memory Layout
- **`conduit_binding<ConduitType, SinkType>`**:
  - `ConduitType& conduit`: Reference to the ingress/egress conduit.
  - `SinkType& sink`: Reference to the downstream event sink.
  - `void (*on_dead)(ConduitType&) = nullptr`: Optional one-shot callback invoked if `conduit.is_alive()` returns `false`.
- **`node_runtime<DomainType, Bindings...>` (`alignas(64)`)**:
  - `DomainType& domain_`: Reference to the node's pre-allocated memory domain.
  - `std::tuple<Bindings...> bindings_`: Compile-time static topology of conduit/sink pairs.
  - `alignas(64) std::atomic<bool> is_running_{false}`: Cache-line-isolated run flag to prevent false sharing when `stop()` is called from an external control thread.
- **`runtime_domain_base<Capacity, Events...>` (`slabflux/core/runtime_domain.hpp`)**:
  - `std::tuple<pool<Events, Capacity>...> pools_`: Fixed-capacity object pools indexed by event type at compile time.

## 3. Algorithms & Invariants
- **CPU Core Pinning (`pin_thread_to_core`)**:
  - On Windows (`_WIN32`), sets the thread affinity mask via `SetThreadAffinityMask` and elevates priority to `THREAD_PRIORITY_TIME_CRITICAL`.
  - On POSIX/Linux, builds a `cpu_set_t` for `core_id` and invokes `pthread_setaffinity_np`.
  - Returns `false` if affinity assignment fails; `node_runtime::run` logs a warning to `std::cerr` and continues execution.
- **Zero-Loop Compile-Time Polling**:
  - `node_runtime::run(int core_id = -1)` pins the calling thread when `core_id >= 0`, stores `is_running_ = true` (`std::memory_order_release`), and loops while `is_running_.load(std::memory_order_acquire)` is `true`.
  - Each iteration expands `bindings_` via `std::apply` and a C++17 fold expression, invoking `SLAB_FORCE_INLINE poll_single(binding)` sequentially with no iterator overhead or virtual calls.
- **Liveness & One-Shot Disconnect Handling**:
  - `poll_single` checks `b.conduit.is_alive()`. When alive, it drains inbound events via `b.conduit.poll_rx(domain_, b.sink)` and flushes outbound data via `b.conduit.poll_tx()`.
  - When dead, if `b.on_dead != nullptr`, it invokes `b.on_dead(b.conduit)` and resets `b.on_dead = nullptr` to guarantee single-invocation semantics.

## 4. Public API & Usage
- `bool slabflux::runtime::pin_thread_to_core(int core_id) noexcept`: Pins the current thread to `core_id`.
- `conduit_binding<C, S> slabflux::runtime::bind_conduit(C& c, S& s)`: Helper factory creating a `conduit_binding<C, S>`.
- `node_runtime(DomainType& domain, Bindings... binds)`: Constructs the runtime with a domain and static bindings.
- `void node_runtime::run(int core_id = -1) noexcept`: Starts the deterministic poll loop, optionally pinning to `core_id`.
- `void node_runtime::stop() noexcept`: Signals the poll loop to terminate (`std::memory_order_release`).
- `runtime_domain_base::make<Event>(args...)`, `get_pool<Event>()`, `release(Event*)`: Domain pool management in `slabflux/core/runtime_domain.hpp`.

## 5. Linked Headers & Related Docs
- Headers:
  - [`slabflux/runtime/node_runtime.hpp`](../../../include/slabflux/runtime/node_runtime.hpp)
  - [`slabflux/core/runtime_domain.hpp`](../../../include/slabflux/core/runtime_domain.hpp)
- Related Docs:
  - [Runtime Index](runtime.index.md)
  - [Runtime Blueprint](blueprint_runtime.md)
  - [Runtime Foundation](foundation_runtime.md)
