# Blueprint: dpdk_ingress.hpp

**Header:** [`include/slabflux/io/dpdk_ingress.hpp`](../../../include/slabflux/io/dpdk_ingress.hpp)

## 1. Architectural Role

`dpdk_ingress` provides zero-syscall, zero-interrupt packet reception over DPDK. It polls `rte_mbuf` bursts directly from a NIC RX queue, prefetches packet payloads into L1-D cache, casts the payload pointer in-place for `PipelineLogic` consumption, and immediately recycles each `rte_mbuf` back to DPDK.

## 2. Core Components & API Quick-Reference

### `template <typename EventType, size_t Capacity, typename PipelineLogic> class alignas(64) dpdk_ingress` (`slabflux::io`)
- **Constructor**: `dpdk_ingress(PipelineLogic& logic, uint16_t port, uint16_t queue)`
  - Binds `logic_`, `port_id_`, and `queue_id_`; initializes `alignas(64) uint64_t full_drop_count_{0}`.
- **Hot-Path Poll**: `SLAB_HOT void poll() noexcept`
  - Fetches up to 32 packets via `rte_eth_rx_burst(port_id_, queue_id_, rx_pkts, 32)`.
  - Issues `rte_prefetch0(rte_pktmbuf_mtod(rx_pkts[i], void*))` across all received packets.
  - For each `mbuf`, casts `EventType* ev = rte_pktmbuf_mtod(mbuf, EventType*)` and invokes `logic_.on_raw_frame(ev, rte_pktmbuf_data_len(mbuf))`.
  - Increments `full_drop_count_` if `on_raw_frame` returns `false`.
  - Frees every `mbuf` immediately via `rte_pktmbuf_free(mbuf)`.

## 3. Integration & Constraints

- **PipelineLogic Contract**: `PipelineLogic` must expose `bool on_raw_frame(EventType* ev, uint16_t len)` (or compatible signature); returning `false` increments `full_drop_count_`.
- **Synchronous Payload Lifetime**: `rte_pktmbuf_free(mbuf)` is called immediately after `on_raw_frame()` returns, so `logic_` must finish reading `ev` (or copy needed state) before returning.
- **Template Parameters**: `Capacity` is accepted as a template parameter for interface consistency but is not used inside `dpdk_ingress` (burst size is fixed at `32`).
- **Header**: [`include/slabflux/io/dpdk_ingress.hpp`](../../../include/slabflux/io/dpdk_ingress.hpp)
- **Sibling Docs**: [foundation_dpdk_ingress.md](foundation_dpdk_ingress.md), [dpdk_ingress.md](dpdk_ingress.md), [blueprint_dpdk.md](blueprint_dpdk.md)
