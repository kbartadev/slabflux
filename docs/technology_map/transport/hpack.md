# SlabFlux Transport: HPACK (`slabflux/transport/hpack.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::transport`: Decodes a variable-length integer according to RFC 7541, Section 5.1.

- Decodes a string literal according to RFC 7541, Section 5.2.
- Decodes a full HTTP/2 header block.

## 2. Declared Symbols
- `struct hpack_header`
- `struct dynamic_header`
- `class hpack_decoder`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/transport/hpack_huffman.hpp`
