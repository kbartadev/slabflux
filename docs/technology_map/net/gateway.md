# SlabFlux Net: Generic Gateway (`slabflux/net/gateway.hpp`)

> **Header status:** Umbrella doc: no single `slabflux/net/gateway.hpp` exists in `include/`; concrete gateway headers include [`slabflux/net/demux_gateway.hpp`](../../../include/slabflux/net/demux_gateway.hpp), [`slabflux/net/tcp_gateway.hpp`](../../../include/slabflux/net/tcp_gateway.hpp), [`slabflux/net/public_tcp_gateway.hpp`](../../../include/slabflux/net/public_tcp_gateway.hpp), and [`slabflux/core/event_gateway.hpp`](../../../include/slabflux/core/event_gateway.hpp).

## 1. Architectural Overview

Polymorphic gateway hierarchies using virtual functions (`vptr` indirection), heap-allocated handlers, or `switch`-based message routing degrade L1 instruction-cache coherency and cause branch mispredictions under high packet rates. This umbrella document establishes SlabFlux's zero-allocation, non-virtual gateway pattern across `slabflux::core::execution` and `slabflux::net`—exemplified by `demux_gateway` in [`slabflux/net/demux_gateway.hpp`](../../../include/slabflux/net/demux_gateway.hpp) alongside concrete transport gateways (`tcp_gateway.hpp`, `public_tcp_gateway.hpp`, `event_gateway.hpp`).

Rather than relying on dynamic dispatch, concrete gateways parameterize `PipelineType` and `ContextType` at compile time and resolve 16-bit wire tags in `O(1)` via a direct-mapped `jump_table_`, preserving L1 instruction-cache coherency and wait-free execution. The pattern supports single-packet synchronous dispatch, software-pipelined batching (`_mm_prefetch` with `_MM_HINT_T0`), and composable P2300-style sender/receiver pipelines (`core::execution::then` + `operator|`).

## 2. Data Structures, Memory Layout & Alignment

### `slabflux::core::execution::then_t<F>`
- Single-field functor wrapper `{ F func; }` enabling `Sender | then(f)` composition into a `noexcept` lambda.

### `slabflux::net::demux_gateway<PipelineType, ContextType = slabflux::DummyContext>`
- **Type Alias**: `using demux_func_t = void(*)(ContextType&, const char*, PipelineType&) noexcept;`
- **Storage**: `std::array<demux_func_t, 65536> jump_table_` — Direct-mapped 16-bit tag table initialized to no-op handlers, eliminating `switch`-statement branch mispredictions.

## 3. Algorithms, Concurrency & Invariants
- **Tag Extraction & Dispatch**: Reads the leading `uint16_t` tag at `raw_buffer` and invokes `jump_table_[tag](ctx, raw_buffer, matrix)`.
- **Payload Offset Invariant**: Bound handlers (`bind<EventType>()`) cast `raw_buffer + 8` to `const EventType*` before calling `matrix.dispatch(ctx, ...)`.
- **Software-Pipelined Batching**: `route_batch` prefetches `raw_buffers[i + 1]` into L1 cache (`_MM_HINT_T0`) while dispatching `raw_buffers[i]`.
- **Zero-Overhead Composition**: `route` wraps the tag lookup and `jump_table_` dispatch inside `core::execution::then(...)` chained onto `upstream` via `operator|`.

## 4. Public API & Signatures
- `slabflux::core::execution::then(F&& f)` / `operator|(Sender&& s, then_t<F> adapter)`
- `demux_gateway()` and `template <typename... Events> demux_gateway(PipelineType&, std::tuple<Events...>*)`
- `template <typename EventType> void bind() noexcept`
- `SLAB_FORCE_INLINE void on_network_bytes_received(ContextType& ctx, const char* raw_buffer, PipelineType& matrix) noexcept` (plus legacy overload omitting `ctx`)
- `SLAB_HOT void route_batch(ContextType& ctx, const char** raw_buffers, size_t count, PipelineType& matrix) noexcept` (plus legacy overload omitting `ctx`)
- `template <typename Sender> SLAB_FORCE_INLINE auto route(ContextType& ctx, Sender&& upstream, PipelineType& matrix) noexcept` (plus overload omitting `ctx`)

## 5. Internal Dependencies
- [`slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/event_gateway.hpp`](../../../include/slabflux/core/event_gateway.hpp)
