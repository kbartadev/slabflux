# Blueprint: Telemetry & Integrity Architecture

**Header:** [`include/slabflux/supplemental/telemetry.hpp`](../../../include/slabflux/supplemental/telemetry.hpp)

## 1. Architectural Role
The telemetry and integrity subsystem provides low-overhead observability, hardware counter access, and memory corruption detection without introducing locks, syscalls, or dynamic logging on the hot path.

## 2. Core Components & API Quick-Reference
- **Supplemental Throughput Wrapper & Scraper** ([`telemetry.hpp`](../../../include/slabflux/supplemental/telemetry.hpp), `namespace slabflux::supplemental`)
  - `template <typename InnerNode> class telemetry_wrapper`: Wraps `InnerNode&` with an `alignas(64) std::atomic<uint64_t> processed_events_{0}`. `on(Event* ev)` increments the counter with `std::memory_order_relaxed` via `on_event()` and forwards to `inner_.on(ev)`. `get_count()` exposes the counter.
  - `class telemetry_scraper`: Registers `telemetry_wrapper<Node>` targets (`register_target`) and polls them every 1 second in `run()` (`stop()` to halt), printing EPS and total count to `std::cout`.
- **Chip & MSR Telemetry** ([`chip_telemetry.hpp`](../../../include/slabflux/core/chip_telemetry.hpp), `namespace slabflux::core`)
  - `struct msr_event` (`consteval msr_event(uint32_t msr_id)`): Predefined `MSR_TSC{0x10}`, `MSR_APERF{0xE8}`, `MSR_MPERF{0xE7}`.
  - `template <msr_event Event> class msr_reader`: `sample()` executes `rdmsr` inline assembly for `Event.id`.
  - `struct alignas(64) chip_telemetry`: Holds `total_packets`, `dropped_packets`, `last_lsn`, `avg_latency_ns`, and `record_arrival(uint64_t lsn)`.
- **Lock-Free Trace Ring** ([`nanoscope_bridge.hpp`](../../../include/slabflux/bridge/nanoscope_bridge.hpp), `namespace slabflux::bridge`)
  - `struct alignas(64) telemetry_event`: `timestamp`, `event_id`, `payload`.
  - `class alignas(64) nanoscope_bridge`: Allocates a 64-byte-aligned 4096-entry ring via `posix_memalign`. `trace(uint32_t id, uint64_t data)` records `__rdtsc()` using `head_.fetch_add(1, std::memory_order_relaxed) & 4095`.
- **Hardware CRC32-C Integrity** ([`integrity_validator.hpp`](../../../include/slabflux/core/integrity_validator.hpp), `namespace slabflux::core`)
  - `class integrity_validator`:
    - `static uint64_t compute_crc32c(const void* data, size_t len) noexcept` — Pipelined SSE4.2 `_mm_crc32_u64` (16-byte unrolled loop + 8-byte step + branchless tail mask).
    - `static uint64_t compute_checksum(const void* data, size_t len) noexcept` — Alias for `compute_crc32c`.
    - `static void verify_or_panic(const void* data, size_t len, uint64_t expected)` — Calls `handle_critical_error` (logs and `std::abort()`) on mismatch.
- **Canary & Memory Poisoning** ([`integrity_guard.hpp`](../../../include/slabflux/core/integrity_guard.hpp), `namespace slabflux::core`)
  - `template<typename T> struct integrity_wrapper`: Wraps `T payload` between `uint64_t head_canary` (`0xCAFEBABECAFEBABE`) and `uint64_t tail_canary` (`0xDEADBEEFDEADBEEF`).
  - `void poison_block(void* ptr, size_t size) noexcept` — Fills freed memory with `0xA5` when `SLAB_DEBUG` is defined.
  - `bool verify_canary(const uint64_t* canary, uint64_t expected) noexcept`

## 3. Integration & Constraints
- **Privileges & ISA**: `msr_reader::sample()` executes `rdmsr` (privileged/ring-0 instruction on x86); `integrity_validator` requires SSE4.2 (`nmmintrin.h`); `nanoscope_bridge` uses `__rdtsc()` and `posix_memalign`.
- **Cache-Line Isolation**: `telemetry_wrapper::processed_events_`, `chip_telemetry`, `telemetry_event`, and `nanoscope_bridge` are `alignas(64)` to prevent false sharing.
- **Headers**: [`telemetry.hpp`](../../../include/slabflux/supplemental/telemetry.hpp), [`chip_telemetry.hpp`](../../../include/slabflux/core/chip_telemetry.hpp), [`nanoscope_bridge.hpp`](../../../include/slabflux/bridge/nanoscope_bridge.hpp), [`integrity_validator.hpp`](../../../include/slabflux/core/integrity_validator.hpp), [`integrity_guard.hpp`](../../../include/slabflux/core/integrity_guard.hpp).
