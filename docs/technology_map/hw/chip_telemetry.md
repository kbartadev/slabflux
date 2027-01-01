# Foundation: chip_telemetry.hpp

**Header:** [`include/slabflux/core/chip_telemetry.hpp`](../../../include/slabflux/core/chip_telemetry.hpp)

## Bibliography
1. Intel Corporation. "Intel® 64 and IA-32 Architectures Software Developer’s Manual", Volume 3 (Model-Specific Registers & TSC).

## 1. Architectural Overview
Namespace: `slabflux::core`

Reading hardware performance counters through OS `perf_event` syscalls or dynamic MSR lookup tables adds syscall overhead and runtime branching on the hot path. Similarly, recording packet-level telemetry into unaligned structures or with unnecessary atomic RMWs introduces false sharing and pipeline stalls in single-writer shared-memory (SHM) producers.

`chip_telemetry.hpp` provides deterministic, zero-overhead hardware counter sampling and shared-memory packet telemetry without heap or syscall overhead. It pairs a `consteval` Model Specific Register (MSR) identifier wrapper (`msr_event`) and compile-time-bound reader (`msr_reader<Event>`) via `rdmsr` with a 64-byte cache-line-aligned `chip_telemetry` block for single-writer SHM packet statistics (`total_packets`, `dropped_packets`, `last_lsn`, `avg_latency_ns`). It is embedded by [`chip_genesis.hpp`](../../../include/slabflux/core/chip_genesis.hpp) and used wherever low-overhead packet accounting or privileged (`ring-0`) hardware counter reads are needed.

## 2. Data Structures, Memory Layout & Alignment

### `struct msr_event`
- `uint32_t id;` — 32-bit hardware MSR address.
- `consteval msr_event(uint32_t msr_id) : id(msr_id) {}` — enforces compile-time MSR constant evaluation.

Predefined `inline constexpr msr_event` constants:
- `MSR_TSC{0x10}` — Time Stamp Counter.
- `MSR_APERF{0xE8}` — Actual Performance Counter.
- `MSR_MPERF{0xE7}` — Maximum Performance Counter.

### `template <msr_event Event> class msr_reader`
Compile-time-specialized MSR reader bound to a non-type template parameter `Event`.

### `struct alignas(64) chip_telemetry`
64-byte cache-line-aligned statistics block intended for direct shared-memory (SHM) writes:
- `uint64_t total_packets;`
- `uint64_t dropped_packets;`
- `uint64_t last_lsn;`
- `float avg_latency_ns;`

Layout occupies 28 bytes of fields padded to 64 bytes (`alignas(64)`).

## 3. Algorithms, Concurrency & Invariants
- **Compile-Time MSR Binding**: `msr_reader<Event>::sample()` passes `Event.id` directly into register `ECX` (`"c" (Event.id)`) for the `rdmsr` instruction, returning `(static_cast<uint64_t>(high) << 32) | low` from `EDX:EAX` with a `"memory"` clobber. Because `rdmsr` is a privileged (ring-0) x86-64 instruction, calling `sample()` in unprivileged user space without kernel/hypervisor support will fault (`#GP`).
- **Telemetry Recording**: `chip_telemetry::record_arrival(uint64_t lsn)` performs non-atomic increments (`total_packets++`) and stores (`last_lsn = lsn`), assuming single-writer ownership per telemetry block.

## 4. Public API & Signatures
- `struct msr_event`:
  - `consteval msr_event(uint32_t msr_id)`
- `inline constexpr msr_event MSR_TSC{0x10}`
- `inline constexpr msr_event MSR_APERF{0xE8}`
- `inline constexpr msr_event MSR_MPERF{0xE7}`
- `template <msr_event Event> class msr_reader`:
  - `SLAB_FORCE_INLINE uint64_t sample() const noexcept` — reads the 64-bit MSR specified by `Event.id` via `rdmsr`.
- `struct alignas(64) chip_telemetry`:
  - `inline void record_arrival(uint64_t lsn) noexcept` — increments `total_packets` and updates `last_lsn`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
