# SlabFlux Bridge: Engine Pulse Bridge ([`engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp))

> **Header status:** No `engine_pulse_bridge.hpp` header exists in `include/slabflux/bridge/`. The sequencing bridge primitives are implemented in [`include/slabflux/bridge/engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp) under `namespace slabflux::bridge`.

## 1. Architectural Overview
Mutex-guarded producer-consumer queues and dynamic event lists introduce kernel context switches, lock contention, and heap allocation jitter on latency-sensitive paths. Without a monotonic sequence barrier, decoupling asynchronous event ingestion from downstream state mutation also prevents passive observers from reading a consistent state snapshot.

`engine_pulse.hpp` implements the `slabflux::bridge` sequencing and transactional barrier layer as a lock-free Single-Producer / Single-Consumer (SPSC) bridge between asynchronous producers and a deterministic consumer loop. It pairs a bounded ring buffer (`spsc_data_bridge`) with a monotonic Logical Sequence Number (LSN) generator (`pulse_execution_context`) and a cache-aligned shared state block (`pulse_shared_state`), enabling zero-allocation event ingestion via `send()`, deterministic batch draining and LSN stamping via `consume()`, and consistent snapshot extraction for passive diagnostic readers via `try_read_wide()`.

## 2. Data Structures, Memory Layout & Alignment

### `struct alignas(64) pulse_shared_state`
64-byte cache-line-aligned state shared between the bridge consumer and passive diagnostic readers:
- `std::atomic<uint64_t> sequence{1}`: Internal monotonic sequence ticket counter.
- `std::atomic<uint64_t> last_lsn{0}`: Globally visible LSN of the most recently retired batch.
- `float positions[256]{0.0f}`: Fixed 256-element spatial tracking array mutated by the consumer's `LogicProcessor`.

### `class pulse_execution_context`
Encapsulates the monotonic sequencing clock:
- `std::atomic<uint64_t> sequence_clock{1}` (private): Monotonic ticket counter incremented per consumed batch.

### `template <typename InputType, size_t RingCapacity = 128> class spsc_data_bridge`
Fixed-capacity SPSC ring buffer and dispatch chassis:
- `pulse_shared_state state`: Shared sequence and spatial state.
- `alignas(64) InputType ring_buffer[RingCapacity]{}`: 64-byte-aligned backing array.
- `std::atomic<uint64_t> write_head{0}`: Producer cursor.
- `std::atomic<uint64_t> read_head{0}`: Consumer cursor.

## 3. Algorithms, Concurrency & Invariants
- **LSN Reservation (`pulse_execution_context::reserve_next`):** Atomically increments `sequence_clock` via `fetch_add(1, std::memory_order_relaxed)` and returns the previous value.
- **SPSC Producer (`spsc_data_bridge::send`):**
  1. Loads `write_head` (`memory_order_relaxed`) and `read_head` (`memory_order_acquire`).
  2. Returns `false` if `(current_w - current_r) >= RingCapacity` (queue saturated).
  3. Writes `ring_buffer[current_w % RingCapacity] = data` and publishes `current_w + 1` to `write_head` (`memory_order_release`).
- **SPSC Consumer (`spsc_data_bridge::consume`):**
  1. Loads `read_head` (`memory_order_relaxed`) and `write_head` (`memory_order_acquire`). Returns immediately if `current_r == current_w`.
  2. Reserves `assigned_lsn = ctx.reserve_next()`, increments `state.sequence` (`relaxed` load followed by `memory_order_release` store), and issues a compiler memory barrier (`asm volatile("" ::: "memory")`).
  3. Drains `[current_r, current_w)`, invoking `processor.process(item, assigned_lsn, state.positions)` for each queued item.
  4. Publishes `current_r` to `read_head` (`memory_order_release`) and `assigned_lsn` to `state.last_lsn` (`memory_order_release`).
- **Diagnostic Snapshot (`try_read_wide`):** Loads `state.last_lsn` (`memory_order_acquire`), copies all 256 elements of `state.positions` into `dest_positions`, and returns `true`.

## 4. Public API & Usage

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

## 5. Linked Headers & Related Docs
- **Header**: [`include/slabflux/bridge/engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp)
- **Internal Dependencies**: [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), `<atomic>`, `<cstdint>`
- **Related Docs**: [engine_pulse.md](./engine_pulse.md), [blueprint_engine_pulse.md](./blueprint_engine_pulse.md), [bridge.index.md](./bridge.index.md)
