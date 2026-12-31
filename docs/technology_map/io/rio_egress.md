# SlabFlux IO: RIO Egress (`slabflux/io/rio_egress.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::io`: Zero-Copy Windows Registered I/O (RIO) Egress Boundary.

- Synchronous true zero-copy outbound transmission loop with batch flushing.

## 2. Declared Symbols
- `class rio_egress`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/security/autologous_isomorphism.hpp`
- `slabflux/transport/wire_protocol.hpp`
