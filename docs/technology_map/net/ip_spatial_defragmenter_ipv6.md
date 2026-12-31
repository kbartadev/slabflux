# SlabFlux Net: IP Spatial Defragmenter IPv6 (`slabflux/net/ip_spatial_defragmenter_ipv6.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::net`: Zero-allocation IPv6 IP Defragmenter.

- Processes an incoming IPv6 fragment.

## 2. Declared Symbols
- `class ip_spatial_defragmenter_ipv6`
- `struct frag_entry`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/core/mpsc_pool.hpp`
- `slabflux/net/raw_tcp_ipv6_frame.hpp`
