# Foundation: Integrity Watchdogs

## 1. Theoretical & Hardware Foundation

Deterministic low-latency engines require both compile-time structural verification and runtime liveness/deadlock supervision without introducing syscalls or cache contention on the hot path:
- **Compile-Time Memory Layout & Cache-Line Isolation**: False sharing occurs when independent variables written by different cores reside on the same 64-byte cache line, triggering MESI invalidations and RFO stalls. Enforcing 64-byte alignment and minimum 64-byte member separation at compile time (`consteval` + `static_assert`) guarantees structural isolation before binary emission.
- **Cycle-Budget Liveness Supervision**: A dedicated supervisor core can monitor a compute core's monotonic progress marker against the CPU Time Stamp Counter (`__rdtsc()`) using `acquire`/`release` atomics. If the marker stalls beyond a configured cycle budget, the supervisor triggers an immediate deterministic abort (and optional anomaly recording) without instrumenting the compute loop with locks or syscalls.
- **Wait-Free Hardware Watchdog Petting**: Direct `ioctl(..., WDIOC_KEEPALIVE, 0)` calls on `/dev/watchdog` incur kernel transitions unsuitable for hot paths. Decoupling hot-path heartbeats (`fetch_add(1, memory_order_relaxed)` on a `alignas(64)` atomic counter) from a background OS thread that polls the counter and issues the `ioctl` keeps the hot path wait-free and syscall-free.

## 2. Grounding in Codebase

- **Headers:**
  - [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
  - [`include/slabflux/sys/liveness_watchdog.hpp`](../../../include/slabflux/sys/liveness_watchdog.hpp)
  - [`include/slabflux/sys/watchdog_shield.hpp`](../../../include/slabflux/sys/watchdog_shield.hpp)
- **Verified Symbols & Invariants:**
  - `slabflux::core::layout_verifier` (`alignment_checks.hpp`):
    - `enforce_cache_aligned<Offset>()` (`Offset % 64 == 0`), `enforce_isolation<Offset1, Offset2>()` (`abs_diff(Offset1, Offset2) >= 64`), and `enforce_offset<ActualOffset, ExpectedOffset>()`.
    - Legacy bridge macros: `SLAB_ENFORCE_OFFSET`, `SLAB_ENFORCE_CACHE_ALIGNED`, `SLAB_ENFORCE_ISOLATION`.
  - `slabflux::sys::LivenessPolicy`, `default_liveness_policy`, and `liveness_watchdog<Policy>` (`liveness_watchdog.hpp`):
    - `default_liveness_policy::is_hung(...)` checks `active_marker == last_marker && (current_tsc - active_marker) > cycle_budget`.
    - `liveness_watchdog::monitor()` polls `__rdtsc()` and `shared_tsc_marker_` (`memory_order_acquire`), indexing a 2-entry function-pointer table (`execute_valid_monitor` issuing `_mm_pause()`, or `execute_void_monitor` calling `tapestry_->engrave_anomaly(fray, 0)` if bound and `std::abort()`).
  - `slabflux::sys::hardware_watchdog` (`watchdog_shield.hpp`):
    - `engage(int timeout_seconds)` opens `/dev/watchdog`, configures `WDIOC_SETTIMEOUT`, and spawns `shield_thread_` to issue `WDIOC_KEEPALIVE` every `500000` µs when `hot_path_heartbeat_` advances.
    - `pet() noexcept` increments `alignas(64) std::atomic<uint64_t> hot_path_heartbeat_` with `memory_order_relaxed`.
    - `~hardware_watchdog()` stops the thread and writes `"V"` (magic close) before closing `fd_`.

## 3. References

1. Serebryany, Dmitri, et al. "AddressSanitizer: A Fast Address Sanity Checker", USENIX ATC, 2012.
2. Castagnoli, G., Brauer, S., and Herrmann, M. "Optimization of Cyclic Redundancy-Check Codes", IEEE Transactions on Communications, 1993.
