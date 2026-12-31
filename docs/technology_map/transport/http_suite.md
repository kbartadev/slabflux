# SlabFlux Transport: HTTP Suite (`slabflux/transport/http_suite.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::transport`: Perfectly Linear L7 Stream Processor.

- Primary execution path triggered directly by the core demuxer.

## 2. Declared Symbols
- `class tcp_stream_session`

## 3. Internal Dependencies
- `slabflux/transport/http.hpp`
- `slabflux/transport/wire_protocol.hpp`
