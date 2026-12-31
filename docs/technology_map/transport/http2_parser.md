# SlabFlux Transport: HTTP/2 Parser (`slabflux/transport/http2_parser.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::transport`: Zero-allocation oriented HTTP/2 Protocol State Machine.

- Parses an HTTP/2 stream and hydrates ANY existing HTTP/1.1 event structure.

## 2. Declared Symbols
- `class http2_parser`
- `enum class status`

## 3. Internal Dependencies
- `slabflux/transport/hpack.hpp`
