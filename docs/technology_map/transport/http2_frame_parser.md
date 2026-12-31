# SlabFlux Transport: HTTP/2 Frame Parser (`slabflux/transport/http2_frame_parser.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::transport`: Parses the 9-byte HTTP/2 frame header.

## 2. Declared Symbols
- `enum class http2_frame_type`
- `struct http2_frame_header`
- `class http2_frame_parser`

## 3. Internal Dependencies
- `slabflux/core/endian.hpp`
- `slabflux/core/hot_path_alignment.hpp`
