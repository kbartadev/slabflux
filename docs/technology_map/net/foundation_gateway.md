# Foundation: gateway.hpp

## 1. Theoretical & Hardware Foundation

In `slabflux::net`, ingress gateway functionality is split between O(1) event demultiplexing (`demux_gateway.hpp`) and predictive ingress load shedding (`backpressure_monitor.hpp`).

1. **Jump-Table Demultiplexing vs. Branch Prediction**: `demux_gateway` replaces conditional `switch` cascades with a 65,536-entry function-pointer table indexed by the packet's `uint16_t` tag, paired with L1 cache prefetching (`_mm_prefetch(..., _MM_HINT_T0)`) for the `N+1` packet in `route_batch` and P2300-style pipe composition (`core::execution::then`) in `route`.
2. **Predictive EWMA Load Shedding**: `load_shedding_router` samples `egress_.approx_size()` and `__rdtsc()` on the network polling thread, computing an instantaneous queue-growth velocity in Q16 fixed point and smoothing it via an IIR EWMA filter (`(velocity_ewma_q16_ * 3 + inst_velocity) / 4`). Packets are dropped before entering `ingress_` when occupancy exceeds 70% of `EgressCapacity` and `velocity_ewma_q16_ > (1 << 14)`.

## 2. Grounding in Codebase

- **Headers:**
  - [`include/slabflux/net/demux_gateway.hpp`](../../../include/slabflux/net/demux_gateway.hpp) (implements the `net` gateway/demultiplexer; there is no separate `gateway.hpp` header)
  - [`include/slabflux/net/backpressure_monitor.hpp`](../../../include/slabflux/net/backpressure_monitor.hpp)
- **Verified Symbols:**
  - `slabflux::net::demux_gateway<PipelineType, ContextType>`: `jump_table_`, `bind<EventType>()`, `on_network_bytes_received(...)`, `route_batch(...)`, `route(...)`, and `slabflux::core::execution::then`.
  - `slabflux::net::load_shedding_router<IngressConduit, EgressConduit>`: `route_incoming_packet(const void* raw_data)`, `velocity_ewma_q16_`, `dropped_frames_`.

## 3. References

1. **Patterson, D. A., & Hennessy, J. L.** (2017). *Computer Organization and Design*. (Jump-tables vs branch prediction analysis).
2. **Levin, M., & Schiper, N.** (2015). *Bypassing the kernel for high-frequency trading*.
