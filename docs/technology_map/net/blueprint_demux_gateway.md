# Blueprint: demux_gateway.hpp

**Header:** [`include/slabflux/net/demux_gateway.hpp`](../../../include/slabflux/net/demux_gateway.hpp)

## 1. Architectural Role
`demux_gateway` is the O(1) inbound event demultiplexer in `slabflux::net`. It maps a 16-bit wire type tag at the start of a raw buffer to a statically bound `PipelineType::dispatch` handler via a 65,536-entry function-pointer jump table, avoiding virtual dispatch and `switch` branch mispredictions. It supports single-frame synchronous dispatch, software-pipelined batch routing, and P2300-style sender pipe composition via `slabflux::core::execution::then`.

## 2. Core Components & API Quick-Reference
- **Execution Shim (`namespace slabflux::core::execution`)**:
  - `template<typename F> struct then_t { F func; };`
  - `template<typename F> SLAB_FORCE_INLINE auto then(F&& f)`
  - `template<typename Sender, typename F> SLAB_FORCE_INLINE auto operator|(Sender&& s, then_t<F> adapter)` — composes `f(s(args...))` as a `noexcept` callable.
- **Class**: `template <typename PipelineType, typename ContextType = slabflux::DummyContext> class demux_gateway` (`namespace slabflux::net`)
  - **Dispatch Table**: `std::array<demux_func_t, 65536> jump_table_`, where `demux_func_t = void(*)(ContextType&, const char*, PipelineType&) noexcept`.
  - **Constructors**:
    - `demux_gateway()` — fills `jump_table_` with no-op handlers.
    - `template <typename... Events> demux_gateway(PipelineType&, std::tuple<Events...>*)` — calls `bind<Events>()` for each event type in the tuple.
  - **Methods**:
    - `template <typename EventType> void bind() noexcept` — binds `jump_table_[EventType::ID]` to `matrix.dispatch(ctx, *reinterpret_cast<const EventType*>(raw_buffer + 8))`.
    - `SLAB_FORCE_INLINE void on_network_bytes_received(ContextType& ctx, const char* raw_buffer, PipelineType& matrix) noexcept` — reads `uint16_t` tag at `raw_buffer` and invokes `jump_table_[tag](ctx, raw_buffer, matrix)`.
    - `SLAB_FORCE_INLINE void on_network_bytes_received(const char* raw_buffer, PipelineType& matrix) noexcept` — overload injecting a default-constructed `ContextType`.
    - `SLAB_HOT void route_batch(ContextType& ctx, const char** raw_buffers, size_t count, PipelineType& matrix) noexcept` — iterates `0..count-1`, prefetches `raw_buffers[i + 1]` (`_mm_prefetch(..., _MM_HINT_T0)`), and dispatches via `jump_table_[tag]`.
    - `SLAB_HOT void route_batch(const char** raw_buffers, size_t count, PipelineType& matrix) noexcept` — overload injecting a default-constructed `ContextType`.
    - `template <typename Sender> SLAB_FORCE_INLINE auto route(ContextType& ctx, Sender&& upstream, PipelineType& matrix) noexcept` — returns `upstream | core::execution::then(...)` dispatching each produced `const char*`.
    - `template <typename Sender> SLAB_FORCE_INLINE auto route(Sender&& upstream, PipelineType& matrix) noexcept` — `DummyContext`/default-context sender overload.

## 3. Integration & Constraints
- **Wire Frame Offset**: `bind<EventType>()` assumes the 16-bit tag is at byte offset `0` (`*reinterpret_cast<const uint16_t*>(raw_buffer)`) and the `EventType` payload begins at `raw_buffer + 8`.
- **Event & Pipeline Requirements**: Each `EventType` must define a compile-time `EventType::ID` convertible to `uint16_t` index in `[0, 65535]`. `PipelineType` must expose `dispatch(ContextType&, const EventType&)`.
- **Memory & Hot-Path Invariants**: Unbound tags default to no-op lambdas (safe against unknown tags, no bounds check needed on `uint16_t`). `jump_table_` occupies `65536 * sizeof(void*)` bytes (512 KiB on 64-bit).
- **Header**: [`include/slabflux/net/demux_gateway.hpp`](../../../include/slabflux/net/demux_gateway.hpp)
- **Sibling Docs**: [demux_gateway.md](demux_gateway.md), [foundation_demux_gateway.md](foundation_demux_gateway.md)
