# Event Gateway ([`event_gateway.hpp`](../../../include/slabflux/core/event_gateway.hpp))

## 1. Architectural Overview
Dispatching events one at a time through virtual interfaces, `std::function` wrappers, or heap-allocated smart pointers introduces per-event indirection, branch misprediction, and allocator jitter on high-throughput pipelines. `slabflux::core::event_gateway` (paired with `event_ref`) serves as the typed data-flow controller in the `slabflux::core` namespace that bridges lock-free `Conduit` channels and `Pool` memory allocators with downstream event-processing callbacks. Supporting both standalone pool consumption (`Conduit = void`) and bound conduit-to-pool pipelines (`drain()`, `consume()`, and `publish()`), alongside packet adapter helpers in `slabflux::core::detail`, it is used by networking and pipeline components such as `demux_gateway` and `slabflux/core.hpp` exports to construct, push, batch-drain, and immediately reclaim events with zero allocator jitter.

## 2. Data Structures, Memory Layout & Alignment
- **`slabflux::core::event_ref<T>`**:
  - `T* ptr_`: Raw pointer wrapper for an event instance.
  - `T* operator->() const`: Dereferences directly to `ptr_`.
- **`template<typename Pool, typename Conduit = void> class event_gateway`**:
  - `Pool& pool_`: Reference to the underlying object pool.
  - `Conduit* bus_ptr_{nullptr}`: Optional pointer to the bound conduit (`nullptr` when constructed without a conduit or when `Conduit` is `void`).

## 3. Algorithms, Concurrency & Invariants
- **Vectorized Batch Drain (`drain`)**:
  - Enforces at compile time via `static_assert(!std::is_void_v<Conduit>, "drain() requires a bound conduit")` that a conduit type is configured.
  - Allocates a stack buffer `EventType* batch[BatchSize]` (default `BatchSize = 16`) and calls `bus_ptr_->pop_batch(batch, BatchSize)`.
  - Returns immediately if `count == 0`.
  - Invokes `func(event_ref<EventType>{batch[i]})` sequentially for `i` in `[0, count)`, then returns all `count` pointers to `pool_` in a single `pool_.release_batch(batch, count)` call.
- **Single-Event Consumption (`consume`)**:
  - External pointer overload: checks `if (ev) [[likely]]`, invokes `func(event_ref<EventType>{ev})`, and returns `ev` via `pool_.release(ev)`.
  - Conduit-pull overload: guarded by `if constexpr (!std::is_void_v<Conduit>)`; checks `bus_ptr_ && bus_ptr_->try_pop(ev)`, invokes `func(event_ref<EventType>{ev})`, and releases `ev` to `pool_`.
- **Ownership-Aware Publication (`publish`)**:
  - Guarded by `if constexpr (!std::is_void_v<Conduit>)`; constructs an event via `pool_.make(std::forward<Args>(args)...)` and, if non-null (`[[likely]]`), pushes it via `bus_ptr_->push(managed)`.
- **Packet Adapters (`slabflux::core::detail`)**:
  - `drop_packet_adapter`: No-op sink for discarded packets.
  - `mapped_packet_adapter`: Casts `raw_buffer + 8` (skipping an 8-byte header) to `const EventType*` and forwards `*reinterpret_cast<const EventType*>(raw_buffer + 8)` to `matrix.dispatch(...)`.

## 4. Public API & Signatures
- `slabflux::core::detail`:
  - `template <typename PipelineType> void drop_packet_adapter(const char*, PipelineType&) noexcept`
  - `template <typename EventType, typename PipelineType> void mapped_packet_adapter(const char* raw_buffer, PipelineType& matrix) noexcept`
- `slabflux::core::event_ref<T>`:
  - `T* operator->() const`
- `slabflux::core::event_gateway<Pool, Conduit = void>`:
  - `explicit event_gateway(Pool& pool) noexcept`
  - `template<typename C = Conduit> requires (!std::is_void_v<C>) event_gateway(Pool& pool, C& bus) noexcept`
  - `template<typename EventType, size_t BatchSize = 16, typename F> SLAB_HOT void drain(F&& func) noexcept`
  - `template<typename EventType, typename F> SLAB_FORCE_INLINE void consume(EventType* ev, F&& func) noexcept`
  - `template<typename EventType, typename F> SLAB_FORCE_INLINE void consume(F&& func) noexcept`
  - `template<typename EventType, typename... Args> SLAB_HOT void publish(Args&&... args) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
