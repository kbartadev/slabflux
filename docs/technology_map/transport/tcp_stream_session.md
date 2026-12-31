# SlabFlux Transport: TCP Stream Session (`slabflux/transport/tcp_stream_session.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::transport`: Pure Stateless Layer-4/5 Stream Execution Policy.

- Linear Stream Reassembly.
- Matrix Realignment: Compresses the linear buffer to reclaim memory space.
- Executes a single state transition against the Protocol Parser.

## 2. Declared Symbols
- `class tcp_stream_session`

## 3. Internal Dependencies
- `slabflux/core/wire_frame_lsn.hpp`
- `slabflux/transport/baremetal_parser.hpp`
- `slabflux/transport/session_context.hpp`
