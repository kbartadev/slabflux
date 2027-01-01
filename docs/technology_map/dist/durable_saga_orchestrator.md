# SlabFlux Dist: Durable Saga Orchestrator ([`slabflux/dist/durable_saga_orchestrator.hpp`](../../../include/slabflux/dist/durable_saga_orchestrator.hpp))

## 1. Architectural Overview
Namespace: `slabflux::dist`

Standard distributed transaction coordinators rely on heap-allocated state objects, mutexes, and blocking I/O syscalls to persist commit and abort records, introducing tail-latency spikes and memory-ordering hazards between payload writes and durability markers. `durable_saga_orchestrator.hpp` (`saga_manager<JournalType>`) implements durability and distributed Saga state management at the persistence boundary by emitting deterministic, 64-byte cache-line-aligned `saga_context` commit and abort markers directly into zero-copy NVMe-mapped journal slots of a parameterized `JournalType` (such as `durable_journal` in `slabflux/io/durable_journal.hpp`). Using `std::memory_order_release` fences and `__rdtsc()` timestamps, it ensures all preceding state mutations are globally visible before the commit or abort marker is committed.

## 2. Data Structures, Memory Layout & Alignment
- **`enum class saga_status : uint8_t`**
  - Enumerators: `pending`, `committed`, `aborted`.
- **`struct alignas(64) saga_context`**
  - Alignment: `alignas(64)` for hardware L1 cache-line isolation (64 bytes total).
  - Fields:
    - `uint64_t saga_id` — Globally unique transaction/saga identifier (8 bytes).
    - `saga_status status` — Current saga lifecycle state (1 byte).
    - `uint64_t start_time_ns` — Timestamp field (8 bytes; populated via `__rdtsc()` on commit/abort markers).
    - `char padding[47]` — Explicit padding to fill the 64-byte cache line.
- **`template<typename JournalType> class saga_manager`**
  - `JournalType& persistence_` — Non-owning reference to the underlying durable journal.

## 3. Algorithms, Concurrency & Invariants
- **Hardware Memory Ordering:** Both `commit_global_state` and `abort_global_state` issue `std::atomic_thread_fence(std::memory_order_release)` before reserving a journal slot, ensuring all preceding payload modifications to the state machine are globally visible prior to writing the saga marker.
- **Zero-Copy Journal Emission:** Calls `persistence_.reserve_slot()` to obtain a direct pointer into the mapped journal buffer. Under the `[[likely]]` (`__builtin_expect(marker != nullptr, 1)`) branch, populates `marker->saga_id`, `marker->status` (`saga_status::committed` or `saga_status::aborted`), and `marker->start_time_ns = __rdtsc()`, then invokes `persistence_.commit_slot()`.
- **Slot Exhaustion:** If `reserve_slot()` returns `nullptr`, the marker write and `commit_slot()` are skipped without throwing (`noexcept`).

## 4. Public API & Signatures
- `enum class saga_status : uint8_t { pending, committed, aborted };`
- `struct alignas(64) saga_context`
- `template<typename JournalType> class saga_manager`
  - `explicit saga_manager(JournalType& j) noexcept`
  - `SLAB_FORCE_INLINE void commit_global_state(uint64_t saga_id) noexcept`
  - `SLAB_FORCE_INLINE void abort_global_state(uint64_t saga_id) noexcept`

## 5. Internal Dependencies
- [`slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp)
