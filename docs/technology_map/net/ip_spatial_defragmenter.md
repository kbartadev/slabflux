# SlabFlux Net: IP Spatial Defragmenter (`slabflux/net/ip_spatial_defragmenter.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::net`: Integrates fragmented datagrams in O(1) via Spatial Hashing.

## 2. Declared Symbols
- `struct ip_reassembly_slot`
- `class ip_spatial_defragmenter`

## 3. Internal Dependencies
- `slabflux/core/endian.hpp`
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/net/raw_tcp_ipv4_frame.hpp`
- `slabflux/net/tcp_wire_engine.hpp`
