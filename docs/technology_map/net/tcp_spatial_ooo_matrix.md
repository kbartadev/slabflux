# SlabFlux Net: TCP Spatial OOO Matrix (`slabflux/net/tcp_spatial_ooo_matrix.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::net`: Flat Matrix for OOO Reassembly.

- Rapid mathematical bitmask shift to aggressively rebase the spatial matrix.
- Stores the raw DPDK hardware buffer natively.
- Retrieves the next contiguous DPDK mbuf exactly in sequence order.

## 2. Declared Symbols
- `struct tcp_spatial_ooo_matrix`
- `struct mbuf_slot`
- `struct rte_mbuf`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
