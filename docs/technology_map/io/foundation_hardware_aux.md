# Foundation: hardware_aux.hpp

## 1. Theoretical & Hardware Foundation

The I/O subsystem bypasses standard kernel socket and VFS mediation layers by coupling NIC/storage hardware descriptor rings directly to pre-allocated, cache-line-aligned host memory:

- **AF_XDP Zero-Copy UMEM Mapping:** User-space memory (`UMEM`) is registered with the kernel XDP socket (`xsk_umem`) and accessed through producer/consumer descriptor rings (`fill_ring_`, `comp_ring_`, `rx_ring_`, `tx_ring_`). Received packets are rematerialized from UMEM offsets (`base_val + desc->addr`) and prefetched into L1D (`_mm_prefetch(..., _MM_HINT_T0)`) without copying packet payloads.
- **`io_uring` SQPOLL Core Affinity:** Egress paths configure `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` and `sq_thread_cpu`, pinning the kernel submission-queue polling thread to a dedicated CPU core to avoid per-packet system calls on the hot path.
- **DPDK Burst & External Buffer Attachment:** DPDK ingress/egress paths acquire packet bursts via `rte_eth_rx_burst`, prefetch packet data with `rte_prefetch0`, pack `rte_mbuf*` pointers into 64-bit `tagged_pointer` tokens (using `_mm512_or_si512`/`_mm512_and_si512` when `__AVX512F__` is enabled), and attach slab memory directly to `rte_mbuf` descriptors via `rte_pktmbuf_attach_extbuf` with custom `rte_mbuf_ext_shared_info` free callbacks.

## 2. Grounding in Codebase

- **Headers:**
  - [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
  - [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
  - [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp)
  - [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)
- **Verified Symbols & Invariants:**
  - `slabflux::io::af_xdp_ingress` (`alignas(64)`, `BATCH_SIZE = 32`), `SovereignUmemProvider`, `XdpFrame`, `xdp_frame_deleter`, `xdp_frame_ptr`.
  - `slabflux::io::baremetal_egress<EventType, Capacity>`: `io_uring` SQPOLL + SQ_AFF egress with `send(const EventType* ev)`.
  - `slabflux::transport::dpdk_duplex<InboundConduit, OutboundConduit, MaxBurstSize, ReclamationPool>` (`alignas(64)`, `MaxBurstSize > 0 && MaxBurstSize <= 64`), `HardwareBurstSource`, `reclamation_policy`.
  - `slabflux::io::dpdk_egress<EventType, Capacity, ConduitType, PoolType>` (`alignas(64)`), `slot_meta`, `slab_free_callback`, `poll()`.

## 3. References

1. **Intel Corporation.** *Intel 64 and IA-32 Architectures Software Developer's Manual, Volume 3*.
2. **Kleen, A.** (2007). *A NUMA API for Linux*. Novell.
