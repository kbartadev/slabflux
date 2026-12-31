# SlabFlux IO: RIO Ingress (`slabflux/io/rio_ingress.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::io`: True Zero-Copy Windows Registered I/O (RIO) Ingress Boundary.

- Unified Memory Layout for a Single Hardware Ingestion Slot.
- Synchronous true zero-copy ingress harvesting loop.

## 2. Declared Symbols
- `class rio_ingress`
- `struct ingress_slot`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/core/memory.hpp`
- `slabflux/transport/wire_protocol.hpp`
