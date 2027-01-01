# SlabFlux Bridge: Engine Pulse ([`engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp))

## 1. Architectural Overview
Namespace: `slabflux::bridge`

Mutex-guarded producer-consumer queues and dynamic event lists introduce kernel context switches, lock contention, and heap allocation jitter on latency-sensitive paths. Without a monotonic sequence barrier, decoupling asynchronous event ingestion from downstream state mutation also prevents passive observers from reading a consistent state snapshot.

The `engine_pulse` subsystem (`engine_pulse.hpp`) addresses this as the high-throughput sequencing and transactional barrier layer within the SlabFlux RTE. It pairs a fixed-capacity lock-free SPSC ring (`spsc_data_bridge`) with a monotonic Logical Sequence Number (LSN) generator (`pulse_execution_context`) and a cache-aligned state block (`pulse_shared_state`), guaranteeing strict monotonic event ordering and gap-less LSN propagation without dynamic memory allocations. Producers push events via `send()`, the consumer drains batches with deterministic LSN assignment via `consume()`, and passive diagnostic readers extract consistent snapshots via `try_read_wide()`.

## 2. Data Structures, Memory Layout & Alignment

### `struct alignas(64) pulse_shared_state`
Encapsulates the global sequence counters and spatial tracking array in a 64-byte cache-aligned structure to isolate intensely updated atomics from surrounding data elements:
- `std::atomic<uint64_t> sequence{1}`: Internal monotonic sequence ticket counter.
- `std::atomic<uint64_t> last_lsn{0}`: Globally visible processed transaction marker.
- `float positions[256]{0.0f}`: Fixed 256-element spatial tracking variables array.

### `class pulse_execution_context`
Monotonic sequencing clock engine context:
- `std::atomic<uint64_t> sequence_clock{1}` (private): Monotonic ticket generator.

### `template <typename InputType, size_t RingCapacity = 128> class spsc_data_bridge`
Deterministic Single-Producer / Single-Consumer dispatch chassis:
- `pulse_shared_state state`: Shared sequence and spatial state.
- `alignas(64) InputType ring_buffer[RingCapacity]{}`: Cache-aligned fixed-capacity ring array.
- `std::atomic<uint64_t> write_head{0}`: Producer cursor.
- `std::atomic<uint64_t> read_head{0}`: Consumer cursor.

## 3. Algorithms, Concurrency & Invariants
- **Monotonic LSN Reservation (`pulse_execution_context::reserve_next`):**
  - Atomically increments `sequence_clock` via `fetch_add(1, std::memory_order_relaxed)` and returns the previous value.
- **SPSC Producer (`spsc_data_bridge::send`):**
  1. Loads `write_head` (`std::memory_order_relaxed`) and `read_head` (`std::memory_order_acquire`).
  2. Checks `(current_w - current_r) >= RingCapacity`; returns `false` if saturated (backpressure).
  3. Writes `ring_buffer[current_w % RingCapacity] = data` and publishes `current_w + 1` to `write_head` (`std::memory_order_release`).
- **SPSC Consumer (`spsc_data_bridge::consume`):**
  1. Loads `read_head` (`std::memory_order_relaxed`) and `write_head` (`std::memory_order_acquire`). Returns immediately if `current_r == current_w`.
  2. Reserves `assigned_lsn = ctx.reserve_next()`, increments `state.sequence` (`relaxed` load, `std::memory_order_release` store), and issues a compiler memory barrier (`asm volatile("" ::: "memory")`).
  3. Drains all queued items `[current_r, current_w)`, invoking `processor.process(item, assigned_lsn, state.positions)` for each item.
  4. Stores `current_r` to `read_head` (`std::memory_order_release`) and publishes `assigned_lsn` to `state.last_lsn` (`std::memory_order_release`) so passive observers see the finalized state after all items in the batch are processed.
- **Diagnostic Extraction (`try_read_wide`):**
  - Loads `state.last_lsn` (`std::memory_order_acquire`), copies all 256 floats from `state.positions` into `dest_positions`, and returns `true`.

## 4. Public API & Signatures
```cpp
namespace slabflux::bridge {

struct alignas(64) pulse_shared_state {
    std::atomic<uint64_t> sequence{1};
    std::atomic<uint64_t> last_lsn{0};
    float positions[256]{0.0f};
};

class pulse_execution_context {
public:
    pulse_execution_context() noexcept = default;
    SLAB_FORCE_INLINE uint64_t reserve_next() noexcept;
};

template <typename InputType, size_t RingCapacity = 128>
class spsc_data_bridge {
public:
    spsc_data_bridge() noexcept;

    [[nodiscard]] SLAB_FORCE_INLINE pulse_shared_state& get_shared_state() noexcept;
    SLAB_FORCE_INLINE bool send(const InputType& data) noexcept;

    template <typename LogicProcessor>
    SLAB_HOT void consume(LogicProcessor& processor, pulse_execution_context& ctx) noexcept;

    SLAB_FORCE_INLINE bool try_read_wide(float* dest_positions, uint64_t& out_lsn) const noexcept;
};

} // namespace slabflux::bridge
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
