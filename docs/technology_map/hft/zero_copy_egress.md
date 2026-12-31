# SlabFlux HFT: Zero Copy Egress (`slabflux/hft/zero_copy_egress.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::hft`: Concept for types that can be converted to a std::span for zero-copy I/O operations.

- Zero-Copy Pre-baked TCP Egress Buffer
- Implicit conversion to std::span for zero-copy I/O.
- Scalar-Packed Patcher.
- The Egress fusion into the Nexus Node.

## 2. Declared Symbols
- `concept IoBufferConvertible`
- `struct prebaked_response`
- `struct fast_patcher`
- `struct egress_engine`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/hw/intrinsics.hpp`
