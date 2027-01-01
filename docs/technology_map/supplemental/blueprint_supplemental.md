# Blueprint: Supplemental Tools

## 1. Architectural Role
Provides off-hot-path and harness utilities for `slabflux::supplemental`: asynchronous decoupled logging, high-rate benchmark load generation, non-deterministic wire fault injection, and thread/core-pinning topology setup. These components keep formatting, `std::cout` I/O, thread creation, and RNG state outside the core compute path.

## 2. Core Components & API Quick-Reference

### `log_event`, `async_logger_node`, & `logger_client`
**Header:** [`async_logger.hpp`](../../../include/slabflux/supplemental/async_logger.hpp)

- `struct log_event`: `{ uint64_t timestamp_ns; uint16_t message_id; uint64_t arg1; uint64_t arg2; }`.
- `template <typename TargetConduit> class async_logger_node`:
  - `explicit async_logger_node(TargetConduit& conduit)`
  - `uint16_t register_message(const std::string& format_str)`: Registers a format template (up to two `{}` placeholders replaced by `arg1` and `arg2`) and returns its `message_id`.
  - `void run() noexcept`: Pops `TargetConduit::value_type` via `conduit_.try_pop(ev)` and writes formatted lines to `std::cout`. Uses `_mm_pause()` for the first 1024 idle polls, then sleeps `100` us.
  - `void stop()`
- `template <typename Domain, typename TargetConduit> class logger_client`:
  - `logger_client(Domain& domain, TargetConduit& conduit)`
  - `SLAB_FORCE_INLINE void log(uint16_t message_id, uint64_t arg1 = 0, uint64_t arg2 = 0) noexcept`: Allocates `log_event` via `domain_.template make<log_event>()`, records `std::chrono::high_resolution_clock::now()`, and pushes to `conduit_.push(std::move(ev))`.

### `blaster_node`
**Header:** [`blaster_node.hpp`](../../../include/slabflux/supplemental/blaster_node.hpp)

- `template <typename PoolType, typename ConduitType, typename EventType> class blaster_node`:
  - `blaster_node(PoolType& pool, ConduitType& conduit, uint64_t num_events_to_blast)`
  - `void run() noexcept`: Tight loop allocating from `pool_.template make<EventType>()` and pushing `ev.get()` to `target_conduit_.push(ev.get())`, calling `ev.release()` on success (or letting RAII return the slot to the pool on backpressure). Reports total events, elapsed seconds, backpressure hits, and throughput (`events/sec`) to `std::cout`.
  - `void stop() noexcept`

### `chaos_engine`
**Header:** [`chaos_engine.hpp`](../../../include/slabflux/supplemental/chaos_engine.hpp)

- `class chaos_engine`: Uses `std::mt19937` seeded from `std::random_device`.
- `void set_probabilities(float drop, float corrupt)`
- `template<typename T> bool process_outgoing(core::wire_frame_lsn<T>& frame)`: Returns `false` with probability `drop_probability_` to simulate packet loss; otherwise XORs a random byte of `frame.payload` with `0xFF` with probability `corruption_probability_` and returns `true`.

### `environment`
**Header:** [`environment.hpp`](../../../include/slabflux/supplemental/environment.hpp)

- `class environment`: Owns `std::vector<std::thread> workers_` and `bool is_running_{false}`.
- `template <typename Node, typename Conduit> void spawn_worker(Node& node, Conduit& rx_conduit, int cpu_core = -1)`: Spawns a worker thread polling `rx_conduit.pop()` -> `node.on(ev)` (yielding via `std::this_thread::yield()` when empty), optionally pinned to `cpu_core` via `pthread_setaffinity_np` (POSIX) or `SetThreadAffinityMask` (Windows).
- `template <typename IONode> void spawn_io_node(IONode& io_node, int cpu_core = -1)`: Spawns a thread calling `io_node.run()`, optionally pinned to `cpu_core`.
- `void start()`: Sets `is_running_ = true`.
- `void wait_for_shutdown()`: Joins all joinable worker threads.
- `void stop()` (also invoked by `~environment()`): Sets `is_running_ = false`.

## 3. Integration & Constraints
- **Startup Ordering with `environment`**: `spawn_worker` lambdas capture `is_running_` and check `while (is_running_)` immediately on thread start. Call `start()` before or ensure worker threads observe `is_running_ == true` (note: `is_running_` is a plain `bool`, not `std::atomic<bool>`).
- **Ownership & Backpressure**: `blaster_node` transfers ownership via `ev.release()` only when `target_conduit_.push(ev.get())` returns `true`; failed pushes rely on `event_ptr` RAII to return the slot to `pool_`.
- **Headers & Sibling Docs**:
  - Headers: [`async_logger.hpp`](../../../include/slabflux/supplemental/async_logger.hpp), [`blaster_node.hpp`](../../../include/slabflux/supplemental/blaster_node.hpp), [`chaos_engine.hpp`](../../../include/slabflux/supplemental/chaos_engine.hpp), [`environment.hpp`](../../../include/slabflux/supplemental/environment.hpp)
  - Sibling Docs: [Supplemental Index](supplemental.index.md), [Supplemental Foundation](foundation_supplemental.md), [Async Logger](async_logger.md), [Blaster Node](blaster_node.md), [Chaos Engine](chaos_engine.md), [Environment](environment.md)
