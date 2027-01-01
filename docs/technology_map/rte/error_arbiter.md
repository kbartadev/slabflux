# Legacy Error Arbiter ([`error_arbiter.hpp`](../../../include/slabflux/rte/error_arbiter.hpp))

## 1. Architectural Overview
Standard error logging (`std::cerr`, `syslog`, or exception throwing) allocates heap memory, formats strings, acquires mutexes, and invokes OS syscalls (`write`, `clock_gettime`), which can stall a deterministic hot-path thread by microseconds to milliseconds and cause false sharing across cores.

In `slabflux::rte`, `error_arbiter` addresses this with a zero-allocation, deterministic, wait-free Single-Producer Single-Consumer (SPSC) error log and arbiter. It records compact, fixed-size 32-byte `error_record` entries into a pre-allocated, heap-free quarantine ring buffer, timestamped via `__rdtsc()` to avoid OS or vDSO syscalls so fault telemetry never disrupts hot-path pipeline determinism. Strict cache-line (`alignas(64)`) isolation separates producer state, consumer state, the global panic flag, cold escalation configuration, and the ring buffer itself. Producers across subsystems (`active_environment`, `compute::simd_engine`, `compute::temporal_guard`, `domain::causal_backbone`, and `core::spsc_conduit`) call `record_error()`, while an out-of-band consumer or `mgmt::management_nanoscope` drains records via `try_pop()` or polls `has_panicked()`. Use `error_arbiter` when hot-path fault telemetry must be captured deterministically without blocking or allocating; new records are dropped if the ring fills to preserve forward progress.

## 2. Data Structures, Memory Layout & Alignment
- `enum class error_severity : uint8_t` — `{ info = 0, warning, error, critical, fatal }`
- `enum class error_domain : uint8_t` — `{ network = 0, storage, compute, config, general }`
- `struct alignas(32) error_record` — Fixed 32-byte record (two records fit per 64-byte L1 cache line):
  - `uint64_t tsc` — Hardware timestamp counter (`__rdtsc()`).
  - `uint64_t lsn` — Causal log sequence number across the distributed mesh.
  - `uint64_t context` — Opaque integer context replacing heap-allocated strings.
  - `uint32_t code` — Compact fault code for O(1) routing.
  - `error_domain domain` — Subsystem category (`uint8_t`).
  - `error_severity severity` — Fault severity (`uint8_t`).
  - `uint16_t pad_` — Explicit padding to enforce exact 32-byte size.
- `template <size_t Capacity = 1024> class alignas(64) error_arbiter`
  - **Compile-time Constraint**: `static_assert((capacity & (capacity - 1)) == 0, "Capacity must be a power of two");`
  - **Type Alias**: `using escalation_fn = void(*)(const error_record&);` (function pointer avoiding `std::function` virtual dispatch/type erasure).
  - **Private Cache-Line Segregated Members**:
    - `struct alignas(64) producer_state { std::atomic<uint64_t> write_cursor{0}; uint64_t cached_read_cursor{0}; } prod_;` — Prevents false sharing (RFO stalls) on the producer hot path.
    - `struct alignas(64) consumer_state { std::atomic<uint64_t> read_cursor{0}; } cons_;` — Isolates consumer cursor onto its own cache line.
    - `alignas(64) std::atomic<bool> panic_flag_{false};` — Dedicated cache line for wait-free watchdog/telemetry polling.
    - `alignas(64) escalation_fn escalation_cb_{nullptr};` and `error_severity escalation_threshold_{error_severity::critical};` — Cold configuration state.
    - `alignas(64) std::array<error_record, capacity> ring_buffer_{};` — Contiguous pre-allocated ring buffer avoiding heap allocations and TLB misses.
  - Non-copyable and non-movable (`error_arbiter(const error_arbiter&) = delete;`, `error_arbiter& operator=(const error_arbiter&) = delete;`).

## 3. Algorithms, Concurrency & Invariants
- **Producer Path (`record_error`)**:
  1. Captures `current_tsc = __rdtsc()` and loads `w_idx = prod_.write_cursor.load(std::memory_order_relaxed)`.
  2. Checks `w_idx - prod_.cached_read_cursor >= capacity` (`[[unlikely]]`). Only if the cached view appears full does it refresh `prod_.cached_read_cursor = cons_.read_cursor.load(std::memory_order_acquire)`. If still full, drops the fault silently (*Teleological Agnosia*) to preserve deterministic forward progress and OOM safety.
  3. Computes `slot = w_idx & (capacity - 1)` in O(1) without division/modulo branches, populates `ring_buffer_[slot]`, and publishes via `prod_.write_cursor.store(w_idx + 1, std::memory_order_release)`.
  4. If `severity >= error_severity::fatal` (`[[unlikely]]`), arms `panic_flag_.store(true, std::memory_order_release)`.
  5. If `severity >= escalation_threshold_ && escalation_cb_ != nullptr` (`[[unlikely]]`), invokes `escalation_cb_(rec)` out-of-band.
- **Consumer Path (`try_pop`)**:
  1. Loads `r_idx = cons_.read_cursor.load(std::memory_order_relaxed)` and `w_idx = prod_.write_cursor.load(std::memory_order_acquire)`.
  2. Returns `false` if `r_idx == w_idx` (empty).
  3. Copies `out_record = ring_buffer_[r_idx & (capacity - 1)]`, advances `cons_.read_cursor.store(r_idx + 1, std::memory_order_release)`, and returns `true`.
- **Panic Check (`has_panicked`)**:
  - Performs `panic_flag_.load(std::memory_order_acquire)`.

## 4. Public API & Signatures
In `namespace slabflux::rte`:
- `enum class error_severity : uint8_t { info = 0, warning, error, critical, fatal };`
- `enum class error_domain : uint8_t { network = 0, storage, compute, config, general };`
- `struct alignas(32) error_record`
- `template <size_t Capacity = 1024> class alignas(64) error_arbiter`
  - `static constexpr size_t capacity = Capacity;`
  - `using escalation_fn = void(*)(const error_record&);`
  - `error_arbiter() noexcept = default;`
  - `~error_arbiter() noexcept = default;`
  - `void set_escalation_policy(error_severity threshold, escalation_fn cb) noexcept`
  - `void record_error(error_domain domain, uint32_t code, error_severity severity, uint64_t lsn, uint64_t context = 0) noexcept`
  - `[[nodiscard]] bool has_panicked() const noexcept`
  - `bool try_pop(error_record& out_record) noexcept`
