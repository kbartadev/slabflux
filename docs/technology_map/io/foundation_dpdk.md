# Foundation: dpdk.hpp

## 1. Theoretical & Hardware Foundation
The `slabflux::io` and `slabflux::transport` kernel-bypass I/O modules eliminate OS network stack mediation by pairing userspace NIC ring polling with zero-copy Slab memory lifecycle management:

- **Userspace Poll-Mode & Kernel-Bypass Ingress**: DPDK Poll Mode Drivers (`rte_eth_rx_burst`) and Linux `AF_XDP` (`xsk_ring_cons` / `xsk_ring_prod`) read NIC DMA descriptors directly in userspace without per-packet interrupts or `sk_buff` allocations. Incoming payloads are prefetched into L1-D cache (`rte_prefetch0` / `_mm_prefetch(..., _MM_HINT_T0)`) prior to parsing.
- **Zero-Copy External Buffer Attachment (`rte_pktmbuf_attach_extbuf`)**: Rather than copying Slab-allocated payloads into DPDK `rte_mbuf` data rooms, DPDK egress attaches `rte_mbuf` headers directly to existing Slab slots with `rte_mbuf_ext_shared_info` callbacks, returning slots to the Slab pool automatically once the NIC finishes DMA transmission.
- **Vectorized Tokenization & Batching**: Ingress and egress paths operate on fixed-size bursts (up to `32` or `MaxBurstSize <= 64` descriptors), with AVX-512 pointer-tagging (`_mm512_loadu_si512`, `_mm512_or_si512`, `_mm512_and_si512`, `_mm512_storeu_si512`) on `dpdk_duplex` ingress when `__AVX512F__` is enabled.
- **Asynchronous Kernel-Polled Egress**: For socket-based egress, `baremetal_egress` uses `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` to offload submission polling to a dedicated kernel thread.

## 2. Grounding in Codebase
- **Verified Headers**:
  - [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp): `slabflux::io::af_xdp_ingress`, `SovereignUmemProvider`, `xdp_frame_deleter`, `xdp_frame_ptr`, `XdpFrame` (`BATCH_SIZE = 32`).
  - [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp): `slabflux::io::baremetal_egress<EventType, Capacity>` (`io_uring` `SQPOLL` egress).
  - [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp): `slabflux::transport::dpdk_duplex<InboundConduit, OutboundConduit, MaxBurstSize, ReclamationPool>`, `HardwareBurstSource`, `reclamation_policy`.
  - [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp): `slabflux::io::dpdk_egress<EventType, Capacity, ConduitType, PoolType>`, `slot_meta`, `slab_free_callback`.

## 3. References
1. **Linux Foundation**. *Data Plane Development Kit (DPDK) Programmer's Guide*.
2. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*.
3. **Karlsson, J., Björek, M., & Fast, P.** (2018). *AF_XDP: Fast Programmable Packet Processing*. Linux Plumbers Conference.
