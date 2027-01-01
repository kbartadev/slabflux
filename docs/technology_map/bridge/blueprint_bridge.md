# Blueprint: IPC & Memory Bridge Architecture

**Header:** [`include/slabflux/net/bridge.hpp`](../../../include/slabflux/net/bridge.hpp)

## 1. Architectural Role
`slabflux::net::bridge` is a minimal, zero-copy hot-path ingress adapter that connects incoming `wire_frame_lsn<Payload>` network frames directly to a 512-bit SIMD compute lane (`slabflux::compute::vector_lane_512<64>`).

## 2. Core Components & API Quick-Reference

### `slabflux::net::bridge<Payload>` (`bridge.hpp`)
- **Member**:
  - `slabflux::compute::vector_lane_512<64>& engine;` — Reference to the target 64-lane AVX-512 compute engine.
- **Hot-Path Method**:
  - `inline void on_raw_frame(const wire_frame_lsn<Payload>* frame) noexcept`:
    1. Captures the hardware Time Stamp Counter via `uint64_t tsc_start = __rdtsc();`.
    2. Propagates the frame payload directly into the vector engine via `engine.propagate(static_cast<float>(frame->payload));`.

## 3. Integration & Constraints
- **Zero-Copy Contract**: `on_raw_frame` takes a `const wire_frame_lsn<Payload>*` pointer directly and performs no heap allocation or intermediate buffering.
- **Type & Hardware Requirements**:
  - `Payload` must be `static_cast`-convertible to `float`.
  - Requires x86 `__rdtsc()` intrinsic support and `slabflux::compute::vector_lane_512<64>` (via `slabflux/compute/vector_lane_512.hpp` and `slabflux/net/matrix_nexus.hpp`).
- **Caller Responsibility**: `frame` must be non-null; `on_raw_frame` dereferences `frame->payload` unconditionally.
- **Header**: [`include/slabflux/net/bridge.hpp`](../../../include/slabflux/net/bridge.hpp)
- **Related Docs**: [foundation_bridge.md](foundation_bridge.md), [bridge.index.md](bridge.index.md)
