# SlabFlux Net: Demux Gateway ([`slabflux/net/demux_gateway.hpp`](../../../include/slabflux/net/demux_gateway.hpp))

## 1. Architectural Overview

High-throughput systems receive varied message types over a single physical pipe, yet traditional protocol demultiplexing relies on `switch` statements, `std::unordered_map` lookups, or virtual `vptr` dispatch—all of which introduce branch mispredictions, hash or pointer-chasing cache misses, or dynamic-allocation overhead on every incoming packet. Spanning `slabflux::core::execution` (a zero-overhead P2300-style pipe adapter shim) and `slabflux::net`, `demux_gateway` serves as SlabFlux's `O(1)`, zero-allocation network event demultiplexer at ingress nodes that route heterogeneous typed wire events into a static `PipelineType`.

`demux_gateway` performs branchless protocol type resolution by mapping a leading 16-bit wire tag directly through a 65,536-entry function-pointer `jump_table_` into `PipelineType::dispatch`. All dispatch paths are `noexcept` and allocation-free, supporting three execution modes: single-frame synchronous dispatch (`on_network_bytes_received`), L1-prefetched batching (`route_batch`), and composable async pipe transformation (`route` via `core::execution::then` and `operator|`).

## 2. Data Structures, Memory Layout & Alignment

### `namespace slabflux::core::execution`
- `template<typename F> struct then_t { F func; }` — Functor wrapper for pipe composition.
- `operator|` — Composes an upstream sender `s` with `then_t<F>` into a `noexcept` lambda forwarding `s(args...)` into `f(...)`.

### `template <typename PipelineType, typename ContextType = slabflux::DummyContext> class demux_gateway`
- **Type Alias**:
  - `using demux_func_t = void(*)(ContextType&, const char*, PipelineType&) noexcept;`
- **Private Field**:
  - `std::array<demux_func_t, 65536> jump_table_` — Full 16-bit tag dispatch table (512 KiB on 64-bit targets). Unbound entries default to a no-op lambda `[](ContextType&, const char*, PipelineType&) noexcept {}`.

## 3. Algorithms, Concurrency & Invariants
1. **Event Binding (`bind<EventType>()`)**:
   - Registers a stateless lambda at `jump_table_[EventType::ID]` that casts `raw_buffer + 8` to `const EventType*` (skipping the 8-byte wire header) and calls `matrix.dispatch(ctx, *reinterpret_cast<const EventType*>(raw_buffer + 8))`.
2. **O(1) Tag Resolution**:
   - Reads `const uint16_t tag = *reinterpret_cast<const uint16_t*>(raw_buffer)` and invokes `jump_table_[tag](ctx, raw_buffer, matrix)` directly, eliminating `switch`/branch mispredictions.
3. **Software-Pipelined Batching (`route_batch`)**:
   - Loops `i` from `0` to `count - 1`. When `i + 1 < count`, prefetches `raw_buffers[i + 1]` into L1 cache via `_mm_prefetch(raw_buffers[i + 1], _MM_HINT_T0)` before dispatching packet `i`.
4. **Composable Async Pipe (`route`)**:
   - Composes `std::forward<Sender>(upstream) | core::execution::then(...)` to embed O(1) tag resolution and dispatch directly into hardware-native execution graphs without intermediate blocking threads.

## 4. Public API & Signatures
### `slabflux::core::execution`
- `template<typename F> SLAB_FORCE_INLINE auto then(F&& f)`
- `template<typename Sender, typename F> SLAB_FORCE_INLINE auto operator|(Sender&& s, then_t<F> adapter)`

### `slabflux::net::demux_gateway`
- `demux_gateway()` — Fills `jump_table_` with no-op handlers.
- `template <typename... Events> demux_gateway(PipelineType&, std::tuple<Events...>*)` — Delegates to `demux_gateway()` and binds all `Events...` via fold expression `(bind<Events>(), ...)`.
- `template <typename EventType> void bind() noexcept` — Registers `EventType` at `jump_table_[EventType::ID]`.
- `SLAB_FORCE_INLINE void on_network_bytes_received(ContextType& ctx, const char* raw_buffer, PipelineType& matrix) noexcept`
- `SLAB_FORCE_INLINE void on_network_bytes_received(const char* raw_buffer, PipelineType& matrix) noexcept` — Legacy overload using a default-constructed `ContextType dummy{}`.
- `SLAB_HOT void route_batch(ContextType& ctx, const char** raw_buffers, size_t count, PipelineType& matrix) noexcept`
- `SLAB_HOT void route_batch(const char** raw_buffers, size_t count, PipelineType& matrix) noexcept` — Legacy overload using `ContextType dummy{}`.
- `template <typename Sender> SLAB_FORCE_INLINE auto route(ContextType& ctx, Sender&& upstream, PipelineType& matrix) noexcept`
- `template <typename Sender> SLAB_FORCE_INLINE auto route(Sender&& upstream, PipelineType& matrix) noexcept` — Overload using `ContextType dummy{}`.

## 5. Internal Dependencies
- [`slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/event_gateway.hpp`](../../../include/slabflux/core/event_gateway.hpp)
