# Foundation: I/O General Architecture

## 1. Theoretical & Hardware Foundation

The SlabFlux `io` subsystem eliminates kernel-space packet copying and per-operation syscall overhead across both network and storage paths by combining three kernel-bypass and asynchronous ring architectures:

- **AF_XDP Zero-Copy Ingress (`af_xdp_ingress.hpp`):** Binds a concept-verified `SovereignUmemProvider` memory pool directly to an `xsk_umem` and `xsk_socket`, polling up to `BATCH_SIZE = 32` RX descriptors per call, rematerializing virtual addresses from UMEM offsets, prefetching payloads (`_mm_prefetch(..., _MM_HINT_T0)`), and recycling frames back to the Fill Ring via `xdp_frame_deleter`.
- **`io_uring` SQPOLL Egress (`baremetal_egress.hpp`):** Configures an `io_uring` ring with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` pinned to `sq_core_id` (with fallback to `IORING_SETUP_SQPOLL` or standard init) to submit non-blocking writes from pinned event memory.
- **DPDK Burst & Zero-Copy External Buffers (`dpdk_duplex.hpp`, `dpdk_egress.hpp`):** Polls NIC RX queues in bursts up to `MaxBurstSize` (up to `64`), prefetches mbuf payloads (`rte_prefetch0`), packs `rte_mbuf*` pointers into `core::tagged_pointer` tokens (vectorized with `_mm512_or_si512`/`_mm512_and_si512` under `__AVX512F__`), and attaches slab memory to TX mbufs via `rte_pktmbuf_attach_extbuf` with per-slot `rte_mbuf_ext_shared_info` reclamation callbacks.

## 2. Grounding in Codebase

- **Headers:**
  - [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
  - [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
  - [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp)
  - [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)
- **Verified Symbols & Invariants:**
  - `slabflux::io::af_xdp_ingress`: `bind_to_nic`, `recycle_frame`, `poll_rx(xdp_frame_ptr* out_frames)`.
  - `slabflux::io::baremetal_egress<EventType, Capacity>`: `send(const EventType* ev)`.
  - `slabflux::transport::dpdk_duplex<InboundConduit, OutboundConduit, MaxBurstSize, ReclamationPool>`: `poll_ingress()`, `poll_egress()`.
  - `slabflux::io::dpdk_egress<EventType, Capacity, ConduitType, PoolType>`: `poll()`.

## 3. References

1. **Høiland-Jørgensen, T., et al.** (2018). *The eXpress Data Path: Fast Programmable Packet Processing in the OS Kernel*. CoNEXT.
2. **Axboe, J.** (2019). *Efficient IO with io_uring*. Linux Kernel Archives.
