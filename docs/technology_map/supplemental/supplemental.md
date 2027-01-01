# Foundation: Supplemental & Chaos Engineering

## Background & Purpose
- **Why It Exists (The Problem):** Core SlabFlux pipelines require strict determinism, zero heap allocations, and no blocking syscalls on the hot path—requirements that are violated if thread orchestration, string-formatted logging, HTTP metrics serving, session maps, or synthetic fault and load harnesses are implemented naively inline with core execution.
- **What It Is For & Where It Fits:** This document is the architectural overview of the `slabflux::supplemental` layer, covering out-of-band orchestration (`environment`), asynchronous logging (`async_logger_node`, `logger_client`), telemetry (`telemetry_wrapper`, `telemetry_scraper`, `telemetry_gateway`), O(1) session isolation (`session_matrix`), and stress/chaos testing (`blaster_node`, `load_generator`, `chaos_engine`). Use these components to operate, observe, isolate, and test SlabFlux pipelines without polluting core deterministic paths.

## 1. Architectural Overview
The `slabflux::supplemental` namespace provides out-of-band orchestration, observability, session isolation, synthetic load generation, and fault-injection utilities that sit outside the deterministic core. These components are designed either to run on dedicated background/housekeeping threads (logging, HTTP metrics, telemetry scraping) or to execute zero-allocation hot-path wrappers (`telemetry_wrapper`, `session_matrix`) without introducing locks or dynamic allocations into core pipelines.

## 2. Data Structures & Memory Layout
- **Environment & Thread Orchestration (`environment.hpp`)**:
  - `environment`: Manages `std::vector<std::thread> workers_` and `bool is_running_{false}`.
- **Asynchronous Logging (`async_logger.hpp`)**:
  - `log_event`: `uint64_t timestamp_ns`, `uint16_t message_id`, `uint64_t arg1`, `uint64_t arg2`.
  - `async_logger_node<TargetConduit>`: Holds `TargetConduit& conduit_` and `std::vector<std::string> format_strings_`.
  - `logger_client<Domain, TargetConduit>`: Holds `Domain& domain_` and `TargetConduit& conduit_`.
- **Telemetry (`telemetry.hpp`, `telemetry_gateway.hpp`)**:
  - `telemetry_wrapper<InnerNode>`: Wraps `InnerNode& inner_` with a cache-line-isolated counter `alignas(64) std::atomic<uint64_t> processed_events_{0}`.
  - `telemetry_scraper`: Holds `std::vector<std::function<uint64_t()>> targets_`.
  - `telemetry_gateway<SlabAllocator, Conduit, TimingWheel>`: Holds `uint16_t port_`, `int server_fd_{-1}`, `std::atomic<bool> is_running_{false}`, and const references to the pool, conduit, and timing wheel.
- **Session Isolation (`session_matrix.hpp`)**:
  - `session_matrix<ContextList, Capacity = 65536>` (`alignas(64)`): Statically enforces power-of-two `Capacity` and pre-allocates `std::array<core::context_vault<Ctxs...>, Capacity> sessions_{}`.
- **Load Generation & Chaos (`blaster_node.hpp`, `load_generator.hpp`, `chaos_engine.hpp`)**:
  - `blaster_node<PoolType, ConduitType, EventType>`: Streams `target_events_` from `pool_` into `target_conduit_`.
  - `load_generator<ConduitType, AllocatorType, EventType>`: Pre-allocates `std::vector<EventType*> pre_allocated_ammo_` during `arm_weapon()` before timing `fire()`.
  - `chaos_engine`: Holds `std::mt19937 gen_`, `float drop_probability_`, and `float corruption_probability_`.

## 3. Algorithms & Invariants
- **Core-Pinned Thread Spawning (`environment`)**:
  - `spawn_worker` runs a `while (is_running_)` loop popping from `rx_conduit` and calling `node.on(ev)` (yielding on empty). `spawn_io_node` invokes `io_node.run()`. Both optionally pin the spawned `std::thread` to `cpu_core` via `pthread_setaffinity_np` (POSIX) or `SetThreadAffinityMask` (Windows).
- **Zero-Allocation Hot-Path Telemetry & Logging**:
  - `telemetry_wrapper::on(Event* ev)` increments `processed_events_` with `std::memory_order_relaxed` on a dedicated 64-byte cache line before forwarding to `inner_.on(ev)`. `telemetry_scraper::run()` samples registered targets once per second and reports Events Per Second (EPS).
  - `logger_client::log` allocates a `log_event` from `domain_.make<log_event>()` and pushes it to `conduit_`; `async_logger_node::run()` formats `"{}"` placeholders off the hot path, spinning with `_mm_pause()` for up to 1024 idle polls before sleeping `100 us`.
  - `telemetry_gateway::start()` spawns a detached worker thread serving `GET /metrics` JSON over TCP (`total_blocks`, `free_blocks`, `utilization_percent`, `approximate_queue_depth`, `current_tick`, `uptime_seconds`).
- **O(1) Session Routing (`session_matrix`)**:
  - `get<Ctx>(ev)` uses `if constexpr (requires { ev.session_id; })` to index `sessions_[ev.session_id & (Capacity - 1)]`, falling back to `sessions_[0]` for global events.
- **Fault Injection (`chaos_engine`)**:
  - `process_outgoing(core::wire_frame_lsn<T>& frame)` drops frames with probability `drop_probability_` (returning `false`) and flips a random byte in `frame.payload` (`^= 0xFF`) with probability `corruption_probability_`.

## 4. Public API & Usage
- `environment`: `spawn_worker(node, rx_conduit, cpu_core = -1)`, `spawn_io_node(io_node, cpu_core = -1)`, `start()`, `wait_for_shutdown()`, `stop()`.
- `async_logger_node`: `register_message(format_str)`, `run()`, `stop()`; `logger_client::log(message_id, arg1 = 0, arg2 = 0)`.
- `telemetry_wrapper`: `on(ev)`, `on_event()`, `get_count()`; `telemetry_scraper`: `register_target(wrapper)`, `run()`, `stop()`.
- `telemetry_gateway`: `start()`, `stop()`.
- `session_matrix`: `get<Ctx>(ev)`, `get_session(session_id)`, `clear_session(session_id)`.
- `blaster_node`: `run()`, `stop()`; `load_generator`: `arm_weapon()`, `fire()`.
- `chaos_engine`: `set_probabilities(drop, corrupt)`, `process_outgoing(frame)`.

## 5. Linked Headers & Related Docs
- Headers:
  - [`slabflux/supplemental/environment.hpp`](../../../include/slabflux/supplemental/environment.hpp)
  - [`slabflux/supplemental/async_logger.hpp`](../../../include/slabflux/supplemental/async_logger.hpp)
  - [`slabflux/supplemental/telemetry.hpp`](../../../include/slabflux/supplemental/telemetry.hpp)
  - [`slabflux/supplemental/telemetry_gateway.hpp`](../../../include/slabflux/supplemental/telemetry_gateway.hpp)
  - [`slabflux/supplemental/session_matrix.hpp`](../../../include/slabflux/supplemental/session_matrix.hpp)
  - [`slabflux/supplemental/blaster_node.hpp`](../../../include/slabflux/supplemental/blaster_node.hpp)
  - [`slabflux/supplemental/load_generator.hpp`](../../../include/slabflux/supplemental/load_generator.hpp)
  - [`slabflux/supplemental/chaos_engine.hpp`](../../../include/slabflux/supplemental/chaos_engine.hpp)
- Related Docs:
  - [Supplemental Index](supplemental.index.md)
  - [Environment](environment.md)
  - [Async Logger](async_logger.md)
  - [Telemetry Gateway](telemetry_gateway.md)
  - [Session Matrix](session_matrix.md)
  - [Blaster Node](blaster_node.md)
  - [Load Generator](load_generator.md)
  - [Chaos Engine](chaos_engine.md)
