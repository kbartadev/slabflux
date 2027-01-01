# Foundation: nanoscope_bridge.hpp

**Header:** [`include/slabflux/bridge/nanoscope_bridge.hpp`](../../../include/slabflux/bridge/nanoscope_bridge.hpp)

## Bibliography
1. Kleppmann, Martin. "Designing Data-Intensive Applications", O'Reilly Media.
2. Herlihy, Maurice, and Shavit, Nir. "The Art of Multiprocessor Programming", Morgan Kaufmann.

## 1. Architectural Overview
Namespace: `slabflux::bridge`

Standard logging and telemetry facilities (formatted I/O, `std::chrono::system_clock` syscalls, mutex-guarded queues, or dynamic allocations) introduce lock contention, kernel transitions, and heap jitter that corrupt tail latency on hot compute paths.

`nanoscope_bridge.hpp` implements a non-blocking, fixed-capacity, 4096-entry cache-line-aligned observability ring buffer (`nanoscope_bridge`) of 64-byte `telemetry_event` records timestamped with `__rdtsc()`. Compute-engine hot paths invoke `trace()` to record `{timestamp, event_id, payload}` with a single relaxed atomic index increment and zero heap allocation, while external observability consumers drain `ring_` under external synchronization. It is used for low-overhead diagnostic event capture on latency-critical execution paths.

## 2. Data Structures, Memory Layout & Alignment

### `struct alignas(64) telemetry_event`
Single-cache-line event record (64 bytes):
- `uint64_t timestamp;` — CPU cycle counter captured via `__rdtsc()`.
- `uint32_t event_id;` — caller-supplied event identifier.
- `uint64_t payload;` — 64-bit event payload.
- Constructors: `telemetry_event() = default;` and `telemetry_event(uint64_t ts, uint32_t id, uint64_t p)`.

### `class alignas(64) nanoscope_bridge`
Cache-line-aligned ring buffer container:
- `telemetry_event* ring_;` — heap-allocated 4096-entry array (`4096 * 64 = 262,144` bytes / 256 KiB), allocated via `::posix_memalign(&mem, 64, sizeof(telemetry_event) * 4096)` to prevent stack overflow and enforce 64-byte physical alignment.
- `std::atomic<uint64_t> head_{0};` — monotonically incremented write index.

## 3. Algorithms, Concurrency & Invariants
- **Slot Indexing**: `trace(uint32_t id, uint64_t data)` claims a slot via `head_.fetch_add(1, std::memory_order_relaxed) & 4095` (power-of-two bitmask wraparound over 4096 entries) and writes `telemetry_event{__rdtsc(), id, data}` directly into `ring_[idx]`.
- **Overwrite Semantics**: The ring buffer is unbounded-overwrite; when more than 4096 events are traced without draining, older slots are overwritten modulo 4096.
- **Memory Ordering**: `head_` is updated with `std::memory_order_relaxed`, and the `ring_[idx]` store is a plain non-atomic write (external synchronization or a memory barrier is required if a concurrent consumer reads `ring_`).
- **Allocation Failure**: The constructor throws `std::bad_alloc()` if `::posix_memalign` returns a non-zero status; the destructor releases `ring_` with `free(ring_)`.

## 4. Public API & Signatures
- `struct alignas(64) telemetry_event`:
  - `telemetry_event() = default`
  - `telemetry_event(uint64_t ts, uint32_t id, uint64_t p)`
- `class alignas(64) nanoscope_bridge`:
  - `nanoscope_bridge()` — allocates the 64-byte-aligned 4096-slot ring buffer; throws `std::bad_alloc` on failure.
  - `~nanoscope_bridge()` — frees `ring_`.
  - `inline void trace(uint32_t id, uint64_t data) noexcept` — records `{__rdtsc(), id, data}` into the next ring slot.
