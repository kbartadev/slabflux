# Blueprint: Integrity Watchdogs

## 1. Architectural Role
SlabFlux enforces memory and liveness integrity through two complementary layers:
1. **Inline Memory Guards & CRC32-C Checksums** (`slabflux::core`): Detect buffer overflows, use-after-free reads, and silent bit corruption before payloads reach business logic.
2. **Supervisor & Hardware Watchdogs** (`slabflux::sys`): Monitor compute-core TSC progress from a supervisor core (`liveness_watchdog`) and pet `/dev/watchdog` from a background thread (`hardware_watchdog`) with zero syscalls on the hot path.

## 2. Core Components & API Quick-Reference

### Memory Canaries & Poisoning ([`integrity_guard.hpp`](../../../include/slabflux/core/integrity_guard.hpp))
- **`template<typename T> struct integrity_wrapper`**
  Wraps `T payload` between `uint64_t head_canary` (expected `0xCAFEBABECAFEBABE`) and `uint64_t tail_canary` (expected `0xDEADBEEFDEADBEEF`).
- **`inline void poison_block(void* ptr, size_t size) noexcept`**
  Fills `[ptr, ptr + size)` with `0xA5` when `SLAB_DEBUG` is defined (no-op in release builds).
- **`inline bool verify_canary(const uint64_t* canary, uint64_t expected) noexcept`**
  Returns `*canary == expected`.

### Hardware CRC32-C Validation ([`integrity_validator.hpp`](../../../include/slabflux/core/integrity_validator.hpp))
- **`class slabflux::core::integrity_validator`**
  - `static inline uint64_t compute_crc32c(const void* data, size_t len) noexcept` — Computes CRC32-C (initial `0xFFFFFFFF`) using SSE4.2 `_mm_crc32_u64` in unrolled 16-byte steps, an 8-byte step, and a masked tail load.
  - `static inline uint64_t compute_checksum(const void* data, size_t len) noexcept` — Alias for `compute_crc32c`.
  - `static inline void verify_or_panic(const void* data, size_t len, uint64_t expected)` — Calls `handle_critical_error("CRITICAL: Bit-corruption detected in Memory!")` (logs and calls `std::abort()`) on mismatch.

### Liveness & Hardware Watchdogs
- **[`liveness_watchdog.hpp`](../../../include/slabflux/sys/liveness_watchdog.hpp)** (`slabflux::sys`):
  - `LivenessPolicy<T, MarkerType>` concept requiring `policy.is_hung(current_tsc, active_marker, last_marker, cycle_budget) -> bool`.
  - `default_liveness_policy::is_hung(...)` returns `true` when `active_marker == last_marker && (current_tsc - active_marker) > cycle_budget`.
  - `template <typename Policy = default_liveness_policy> class liveness_watchdog`: constructed with `(uint64_t max_cycles, std::atomic<uint64_t>& marker)`; `monitor()` polls `__rdtsc()` on a supervisor core and aborts (optionally engraving via `security::semiotic_tapestry::engrave_anomaly`) on hang; `stop()` halts monitoring; `checkpoint()` emits a compiler memory barrier.
- **[`watchdog_shield.hpp`](../../../include/slabflux/sys/watchdog_shield.hpp)** (`slabflux::sys`):
  - `class hardware_watchdog`: `engage(int timeout_seconds)` opens `/dev/watchdog`, sets `WDIOC_SETTIMEOUT`, and spawns a 500 ms background thread calling `WDIOC_KEEPALIVE` when `hot_path_heartbeat_` advances. `pet() noexcept` performs a wait-free `fetch_add(1, std::memory_order_relaxed)` with zero syscalls. Destructor writes `"V"` and closes the fd.

## 3. Integration & Constraints
- **ISA requirement**: `integrity_validator` requires SSE4.2 (`<nmmintrin.h>`).
- **Related headers**:
  - [`include/slabflux/core/integrity_guard.hpp`](../../../include/slabflux/core/integrity_guard.hpp)
  - [`include/slabflux/core/integrity_validator.hpp`](../../../include/slabflux/core/integrity_validator.hpp)
  - [`include/slabflux/sys/liveness_watchdog.hpp`](../../../include/slabflux/sys/liveness_watchdog.hpp)
  - [`include/slabflux/sys/watchdog_shield.hpp`](../../../include/slabflux/sys/watchdog_shield.hpp)
