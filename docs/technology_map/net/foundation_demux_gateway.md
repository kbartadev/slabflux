# Foundation: demux_gateway.hpp

**Header:** [`include/slabflux/net/demux_gateway.hpp`](../../../include/slabflux/net/demux_gateway.hpp)

## 1. Theoretical & Hardware Foundation

`demux_gateway` replaces branch-heavy `switch` dispatch over packet type tags with an O(1) direct-indexed function-pointer jump table and software-pipelined cache prefetching.

1. **O(1) Jump-Table Dispatch**: A fixed 65,536-entry table (`std::array<demux_func_t, 65536> jump_table_`) covers the full `uint16_t` tag space. Unbound slots default to a no-op lambda, eliminating bounds checks and branch misprediction chains on the hot path.
2. **Software-Pipelined Batching**: `route_batch` overlaps memory latency with execution by issuing `_mm_prefetch(raw_buffers[i + 1], _MM_HINT_T0)` into L1 cache for the next packet before invoking `jump_table_[tag]` on the current packet.
3. **Composable Pipe Adapter**: `slabflux::core::execution::then` and `operator|` provide a lightweight P2300-style functional composition shim, allowing `demux_gateway::route` to attach directly to an upstream byte-producing sender without virtual dispatch or intermediate threads.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/net/demux_gateway.hpp`](../../../include/slabflux/net/demux_gateway.hpp)
- **Execution Shim (`slabflux::core::execution`):** `then_t<F>`, `then(F&&)`, `operator|(Sender&&, then_t<F>)`.
- **Primary Class:** `slabflux::net::demux_gateway<PipelineType, ContextType = slabflux::DummyContext>`
- **Key Members & Methods:**
  - `jump_table_`: `std::array<demux_func_t, 65536>` where `demux_func_t = void(*)(ContextType&, const char*, PipelineType&) noexcept`.
  - `bind<EventType>()`: Registers `EventType::ID` to call `matrix.dispatch(ctx, *reinterpret_cast<const EventType*>(raw_buffer + 8))`.
  - `on_network_bytes_received(...)`: Synchronous O(1) single-packet dispatch via `uint16_t` tag lookup.
  - `route_batch(...)`: Software-pipelined batch loop using `_mm_prefetch(..., _MM_HINT_T0)`.
  - `route(...)`: Composes an upstream sender with `core::execution::then`.

## 3. References

1. **Gamsa, A., et al.** (1999). *Tornado: Maximizing Locality and Concurrency in a Shared Memory Multiprocessor*. OSDI. (Tagged pointers and spatial dispatch).
2. **Kleen, A.** (2007). *A NUMA API for Linux*. Novell.
