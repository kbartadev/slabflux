# SlabFlux Core: Liveness & Hardware Watchdogs

## 1. Architectural Overview
Standard OS timers (`timerfd`, `usleep`-based monitors) and direct `/dev/watchdog` `ioctl` syscalls on an execution thread introduce kernel scheduling jitter, syscall latency, and lock contention that violate deterministic hot-path budgets. Conversely, a pinned, busy-spinning compute thread that silently deadlocks or enters an infinite loop cannot be detected by the OS scheduler as idle, risking prolonged hangs or stale state emission.

The `slabflux::sys` liveness and hardware watchdog primitives provide non-blocking, hot-path-safe liveness monitoring and hardware deadlock protection across compute and supervisor cores. Specifically, `liveness_watchdog<Policy>` ([`liveness_watchdog.hpp`](../../../include/slabflux/sys/liveness_watchdog.hpp)) monitors a compute core's TSC marker from a supervisor core; `hardware_watchdog` ([`watchdog_shield.hpp`](../../../include/slabflux/sys/watchdog_shield.hpp)) decouples `/dev/watchdog` `ioctl` keepalives onto a background thread fed by wait-free `pet()` increments; and `shared_heartbeat` ([`heartbeat_monitor.hpp`](../../../include/slabflux/sys/heartbeat_monitor.hpp)) and `lsn_heartbeat` ([`lsn_heartbeat.hpp`](../../../include/slabflux/sys/lsn_heartbeat.hpp)) provide cache-line-aligned atomic progress markers for compute loops. Use these primitives when wiring supervisor-core stall detection, hardware watchdog feeding, or LSN/TSC progress publication for pinned compute loops, optionally paired with `security::semiotic_tapestry` for anomaly recording. Note that there is no `integrity_watchdogs.hpp` or `failover_orchestrator` in `include/slabflux/`; all watchdog and heartbeat primitives live under `include/slabflux/sys/`.

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename Policy = default_liveness_policy> class liveness_watchdog`** ([`liveness_watchdog.hpp`](../../../include/slabflux/sys/liveness_watchdog.hpp)):
  - `const uint64_t cycle_budget_`: Maximum allowed TSC cycles without marker progress.
  - `std::atomic<uint64_t>& shared_tsc_marker_`: Reference to the monitored core's TSC marker.
  - `std::atomic<bool> active_{true}`: Supervisor loop control flag.
  - `const security::semiotic_tapestry* tapestry_{nullptr}`: Optional anomaly recording target.
- **`class hardware_watchdog`** ([`watchdog_shield.hpp`](../../../include/slabflux/sys/watchdog_shield.hpp)):
  - `int fd_{-1}`: File descriptor for `/dev/watchdog`.
  - `alignas(64) std::atomic<uint64_t> hot_path_heartbeat_{0}`: Cache-line-aligned counter incremented on the hot path.
  - `std::atomic<bool> active_{false}` and `std::thread shield_thread_`: Background thread issuing `ioctl` keepalives.
- **`struct alignas(64) shared_heartbeat`** ([`heartbeat_monitor.hpp`](../../../include/slabflux/sys/heartbeat_monitor.hpp)):
  - `std::atomic<uint64_t> sequence{0}`, `std::atomic<uint64_t> last_tsc{0}`.
- **`struct alignas(64) lsn_heartbeat`** ([`lsn_heartbeat.hpp`](../../../include/slabflux/sys/lsn_heartbeat.hpp)):
  - `std::atomic<uint64_t> current_lsn{0}`, `std::atomic<uint64_t> state_hash{0}`, `std::atomic<uint64_t> last_tsc{0}`.

## 3. Algorithms, Concurrency & Invariants
- **TSC Liveness Monitoring (`liveness_watchdog::monitor`):**
  - Runs on a supervisor core while `active_.load(std::memory_order_relaxed)` is true.
  - Reads `current_tsc = __rdtsc()` and `active_marker = shared_tsc_marker_.load(std::memory_order_acquire)`, then evaluates `Policy::is_hung(current_tsc, active_marker, last_marker, cycle_budget_)`.
  - `default_liveness_policy::is_hung` returns `true` when `active_marker == last_marker && (current_tsc - active_marker) > cycle_budget_`.
  - Uses a branchless 2-entry function pointer table (`aphasic_horizon_[2]`): index `0` calls `execute_valid_monitor` (`_mm_pause()`), while index `1` calls `execute_void_monitor`, which invokes `tapestry_->engrave_anomaly(fray, 0)` (if bound), logs to `std::cerr`, and calls `std::abort()`.
- **Hardware Watchdog Shield (`hardware_watchdog`):**
  - `engage(timeout_seconds)` opens `/dev/watchdog` (`O_WRONLY | O_CLOEXEC`), sets timeout via `ioctl(fd_, WDIOC_SETTIMEOUT, &timeout_seconds)`, and spawns `shield_thread_` polling `hot_path_heartbeat_` every `500000` us (`usleep(500000)`), issuing `ioctl(fd_, WDIOC_KEEPALIVE, 0)` only when the counter advances.
  - `pet()` performs a wait-free `hot_path_heartbeat_.fetch_add(1, std::memory_order_relaxed)` with zero syscalls.
  - `~hardware_watchdog()` stops `shield_thread_`, writes `"V"` (magic close) to `fd_`, and closes `fd_`.
- **Heartbeat Publishing:**
  - `pulse_heartbeat(shared_heartbeat&)` increments `sequence` and stores `__rdtsc()` (`memory_order_relaxed`).
  - `publish_progress(lsn_heartbeat&, lsn, hash)` stores `current_lsn` and `state_hash` (`memory_order_relaxed`) followed by `last_tsc` (`__rdtsc()` with `memory_order_release`).

## 4. Public API & Usage
- `liveness_watchdog<Policy>`: `liveness_watchdog(uint64_t max_cycles, std::atomic<uint64_t>& marker)`, `bind_tapestry(...)`, `monitor()`, `stop()`, `checkpoint()`.
- `hardware_watchdog`: `void engage(int timeout_seconds)`, `inline void pet() noexcept`.
- `pulse_heartbeat(shared_heartbeat& hb) noexcept`, `publish_progress(lsn_heartbeat& hb, uint64_t lsn, uint64_t hash) noexcept`.

## 5. Linked Headers & Related Docs
- [`include/slabflux/sys/liveness_watchdog.hpp`](../../../include/slabflux/sys/liveness_watchdog.hpp)
- [`include/slabflux/sys/watchdog_shield.hpp`](../../../include/slabflux/sys/watchdog_shield.hpp)
- [`include/slabflux/sys/heartbeat_monitor.hpp`](../../../include/slabflux/sys/heartbeat_monitor.hpp)
- [`include/slabflux/sys/lsn_heartbeat.hpp`](../../../include/slabflux/sys/lsn_heartbeat.hpp)
- [`include/slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
