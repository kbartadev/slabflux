# SlabFlux Transport: Egress Envelope (`slabflux/transport/egress_envelope.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::transport`: Stateless L4/L5 Stream Boundary Defragmentation Engine.

- Primary execution entry point invoked directly by the core demuxer.

## 2. Declared Symbols
- `class tcp_stream_defragmenter`

## 3. Internal Dependencies
- `slabflux/transport/baremetal_parser.hpp`
- `slabflux/transport/session_context.hpp`
