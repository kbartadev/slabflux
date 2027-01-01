# SLABFLUX Supplemental Technology Map: Index

**Why it exists:** Operations such as human-readable log formatting, HTTP metrics serving, synthetic load generation, fault injection, and OS thread creation introduce heap allocations, syscalls, and scheduling jitter if placed on the critical compute path. The `supplemental` subsystem isolates these supporting capabilities onto background threads, initialization-time setup, or zero-allocation wrappers.

**How it fits into SlabFlux:** `environment` pins worker and I/O threads to dedicated CPU cores during startup. Hot-path components emit fixed-size `log_event` structs via `logger_client` to `async_logger_node` across a lock-free conduit, route per-session state in $O(1)$ via `session_matrix` (`core::context_vault`), and expose read-only pool/conduit/timing-wheel metrics through `telemetry_gateway`. For testing and benchmarking, `blaster_node`, `load_generator`, and `chaos_engine` drive controlled traffic and wire faults.

## 1. Extended Utilities
- [Blueprint: Supplemental](./blueprint_supplemental.md) — Architectural role, API quick-reference, and ownership constraints for off-hot-path logging, load generation, chaos injection, and thread topology.
- [Foundation: Supplemental](./foundation_supplemental.md) — Rationale for decoupled logging, zero-allocation benchmarking, stochastic fault injection, and OS thread-affinity pinning.

## 2. Components & Additional References
- [Async Logger Docs](./async_logger.md) — Lock-free hot-path `logger_client` and background `async_logger_node` with `_mm_pause()` / `100 us` adaptive backoff.
- [Chaos Engine Docs](./chaos_engine.md) — `std::mt19937`-based fault injector (`chaos_engine`) simulating packet drops and payload bit-flips (`^= 0xFF`) on `core::wire_frame_lsn<T>` frames.
- [Supplemental Docs](./supplemental.md) — Consolidated reference covering `environment`, `async_logger`, `telemetry_wrapper`/`telemetry_scraper`, `telemetry_gateway`, `session_matrix`, `blaster_node`, `load_generator`, and `chaos_engine`.

## Source-Aligned Header Docs
- [Blaster Node Docs](./blaster_node.md) — Zero-allocation benchmark driver (`blaster_node`) saturating a target conduit from a wait-free pool with RAII backpressure reclamation.
- [Load Generator Docs](./load_generator.md) — Two-phase stress-test driver (`load_generator`) that pre-allocates event pointers (`arm_weapon()`) before timing a tight push loop (`fire()`).
- [Session Matrix Docs](./session_matrix.md) — Cache-line-aligned, fixed-capacity array of `core::context_vault` slots indexed in $O(1)$ by `session_id & (Capacity - 1)`.
- [Telemetry Gateway Docs](./telemetry_gateway.md) — Detached background HTTP/1.1 server serving read-only JSON `/metrics` from the slab pool, conduit, and timing wheel.

## Additional Components
- [Environment Docs](./environment.md) — Initialization-time thread manager (`environment`) that spawns worker and I/O threads with optional `pthread_setaffinity_np` / `SetThreadAffinityMask` core pinning.
