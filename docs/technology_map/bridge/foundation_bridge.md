# Foundation: Network-to-Compute Ingress Bridge

**Header:** [`include/slabflux/net/bridge.hpp`](../../../include/slabflux/net/bridge.hpp)

## 1. Theoretical & Hardware Foundation
`slabflux::net::bridge` is a thin, zero-copy ingress adapter that connects wire-format frames (`wire_frame_lsn<Payload>`) directly to a 512-bit SIMD compute lane (`slabflux::compute::vector_lane_512<64>`):

- **Direct Frame-to-Register Handoff**: `on_raw_frame` takes a `const wire_frame_lsn<Payload>*` pointer without intermediate heap allocation or queue copying, forwarding `static_cast<float>(frame->payload)` into `engine.propagate(...)`.
- **Cycle-Level Latency Timestamping**: Before invoking `engine.propagate(...)`, `on_raw_frame` reads the x86 hardware Time Stamp Counter via `__rdtsc()` (`uint64_t tsc_start = __rdtsc()`), enabling sub-microsecond ingress latency measurement without OS clock syscalls.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/net/bridge.hpp`](../../../include/slabflux/net/bridge.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::net::bridge<Payload>` (`struct`):
    - `slabflux::compute::vector_lane_512<64>& engine` — reference to the target SIMD compute lane.
    - `inline void on_raw_frame(const wire_frame_lsn<Payload>* frame) noexcept` — captures `__rdtsc()` and invokes `engine.propagate(static_cast<float>(frame->payload))`.

## 3. References
1. **Intel Corporation**. *Intel 64 and IA-32 Architectures Software Developer's Manual*. (Time-Stamp Counter `RDTSC` and AVX-512 register operations).
