# Foundation: dpdk_ingress.hpp

**Header:** [`include/slabflux/io/dpdk_ingress.hpp`](../../../include/slabflux/io/dpdk_ingress.hpp)

## 1. Theoretical & Hardware Foundation
`dpdk_ingress` implements a zero-syscall, zero-interrupt DPDK Poll Mode Driver (PMD) ingress stage:

- **User-Space Burst Polling**: `rte_eth_rx_burst` pulls up to 32 received `rte_mbuf*` descriptors directly from NIC DMA memory mapped into userspace, avoiding kernel transitions and interrupt handling latency.
- **L1-D Cache Prefetch Pipeline**: Before parsing any packet in the burst, `poll()` iterates over the received `rte_mbuf*` array and issues `rte_prefetch0(rte_pktmbuf_mtod(rx_pkts[i], void*))` to hide DRAM/PCIe read latency by staging packet headers in L1-D cache.
- **Zero-Copy In-Place Dispatch & False-Sharing Isolation**: Packet payloads are cast directly in place (`rte_pktmbuf_mtod(mbuf, EventType*)`) and passed to `logic_.on_raw_frame(ev, rte_pktmbuf_data_len(mbuf))`, followed immediately by `rte_pktmbuf_free(mbuf)`. The class and its `full_drop_count_` counter are `alignas(64)` to prevent cache-line false sharing.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/io/dpdk_ingress.hpp`](../../../include/slabflux/io/dpdk_ingress.hpp)
- **Namespace**: `slabflux::io`
- **Verified Symbols & Invariants**:
  - `template <typename EventType, size_t Capacity, typename PipelineLogic> class alignas(64) dpdk_ingress`:
    - `alignas(64) uint64_t full_drop_count_{0}`: Incremented when `logic_.on_raw_frame(...)` returns `false`.
    - `SLAB_HOT void poll() noexcept`: Polls up to 32 packets via `rte_eth_rx_burst(port_id_, queue_id_, rx_pkts, 32)`, prefetches each payload with `rte_prefetch0`, invokes `logic_.on_raw_frame(ev, rte_pktmbuf_data_len(mbuf))`, and recycles each mbuf with `rte_pktmbuf_free(mbuf)`.

## 3. References
1. **Linux Foundation**. *Data Plane Development Kit (DPDK) Programmer's Guide* (Poll Mode Driver and `rte_mbuf` specifications).
2. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual* (Hardware prefetching).
