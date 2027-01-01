# SlabFlux SUPPLEMENTAL: Environment ([`slabflux/supplemental/environment.hpp`](../../../include/slabflux/supplemental/environment.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Manually spawning `std::thread` instances, writing per-platform (`pthread_setaffinity_np` vs. `SetThreadAffinityMask`) CPU pinning boilerplate, and coordinating start, stop, and join lifecycles across worker and I/O threads is error-prone and clutters application startup code. Unpinned worker threads also suffer OS scheduler migrations and cache thrashing.
- **What It Is For & Where It Fits:** `environment.hpp` provides an initialization-time topology builder (`environment`) in `slabflux::supplemental` that spawns core-pinned worker loops (`spawn_worker` polling an `rx_conduit` and dispatching to `node.on(ev)`) and I/O node threads (`spawn_io_node` running `io_node.run()`), plus `start()`, `wait_for_shutdown()`, and `stop()`. Use it at process startup to wire and pin pipeline threads outside the `O(1)` hot path.

## 1. Architectural Overview
Namespace: `slabflux::supplemental`

`environment.hpp` provides a declarative initialization-time topology builder (`environment`) that manages worker and I/O threads, optional OS-level CPU core pinning, and coordinated shutdown. It operates strictly outside the hot-path `O(1)` core physics.

## 2. Data Structures & Memory Layout
`class environment`:

| Member | Visibility | Type | Default | Purpose |
| :--- | :--- | :--- | :--- | :--- |
| `workers_` | `private` | `std::vector<std::thread>` | Empty | Owns spawned worker and I/O node threads |
| `is_running_` | `private` | `bool` | `false` | Run-loop flag polled by spawned worker threads |

- Cross-platform thread affinity helper `pin_thread_to_core(std::thread& t, int core_id)` uses `SetThreadAffinityMask` on `_WIN32` and `pthread_setaffinity_np` with `cpu_set_t` on POSIX platforms.

## 3. Algorithms & Invariants
- **Worker Spawning (`spawn_worker`)**:
  - Launches a `std::thread` that loops `while (is_running_)`, popping events from `rx_conduit.pop()`. If an event is returned, invokes `node.on(ev)` (relying on RAII scope exit to return `ev` to its pool); otherwise calls `std::this_thread::yield()`.
  - Calls `pin_thread_to_core(workers_.back(), cpu_core)` (no-op when `cpu_core < 0`).
  - **Lifecycle Ordering**: Because `is_running_` defaults to `false` and is checked immediately by the worker thread, `start()` must be called before `spawn_worker()`, or the worker thread may observe `is_running_ == false` and exit before `start()` executes.
- **I/O Node Spawning (`spawn_io_node`)**:
  - Launches a `std::thread` that invokes `io_node.run()` and pins it to `cpu_core`.
- **Start / Wait / Stop**:
  - `start()` sets `is_running_ = true`.
  - `wait_for_shutdown()` joins every `joinable()` thread in `workers_`.
  - `stop()` sets `is_running_ = false`; `~environment()` invokes `stop()`. Note that `~environment()` does not join `workers_`, so callers should invoke `wait_for_shutdown()` before destruction if threads are still running.

## 4. Public API & Signatures
```cpp
namespace slabflux::supplemental {

class environment {
public:
    environment() = default;
    ~environment();

    template <typename Node, typename Conduit>
    void spawn_worker(Node& node, Conduit& rx_conduit, int cpu_core = -1);

    template <typename IONode>
    void spawn_io_node(IONode& io_node, int cpu_core = -1);

    void start();
    void wait_for_shutdown();
    void stop();
};

}
```

## 5. Internal Dependencies
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp)
