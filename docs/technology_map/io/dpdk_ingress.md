# SlabFlux I/O: dpdk_ingress ([`slabflux/io/dpdk_ingress.hpp`](../../../include/slabflux/io/dpdk_ingress.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard kernel socket reception (`recv`, `epoll`) triggers hardware interrupts, context switches, `sk_buff` allocations, and kernel-to-user-space copies, introducing tail-latency spikes and cache misses under high packet rates.
- **What It Is For & Where It Fits:** `slabflux::io::dpdk_ingress` is the dedicated NIC receive stage running on a core-pinned ingress thread. It polls a `(port_id, queue_id)` RX ring in 32-packet bursts via `rte_eth_rx_burst`, prefetches payloads into L1-D cache, dispatches `EventType*` pointers in-place to a downstream `PipelineLogic` (`on_raw_frame`), and immediately frees each `rte_mbuf`. Use it as the inbound DPDK NIC source feeding downstream parsing or pipeline stages.

## 1. Architectural Overview
`slabflux::io::dpdk_ingress` handles high-velocity Ethernet frame ingestion directly from a DPDK NIC receive queue, bypassing kernel socket and `sk_buff` allocations.

- **Execution & Concurrency Model:** Zero-syscall, zero-interrupt poll-mode loop (`SLAB_HOT void poll() noexcept`) designed for a dedicated core-pinned ingress thread servicing a single `(port_id, queue_id)` pair.
- **Memory Model:** Resolves `EventType*` pointers in-place inside DPDK `rte_mbuf` DMA memory (`rte_pktmbuf_mtod`), dispatches them synchronously to `PipelineLogic::on_raw_frame`, and immediately recycles each `rte_mbuf` via `rte_pktmbuf_free`.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename EventType, size_t Capacity, typename PipelineLogic> class alignas(64) dpdk_ingress`
Class-level 64-byte alignment (`alignas(64)`).

Private fields:
- `PipelineLogic& logic_` — Downstream frame handler invoked for each received packet.
- `uint16_t port_id_` — DPDK Ethernet port identifier.
- `uint16_t queue_id_` — DPDK RX queue index.
- `alignas(64) uint64_t full_drop_count_{0}` — Cache-line-isolated counter tracking frames rejected by `logic_.on_raw_frame(...)`.

## 3. Algorithms, Concurrency & Invariants
In `poll()`:
1. **Vectorized Burst Reception:** Calls `rte_eth_rx_burst(port_id_, queue_id_, rx_pkts, 32)` to harvest up to 32 `rte_mbuf*` descriptors in a single PMD call. If `nb_rx == 0` (`SL_EXPECT_TRUE`), returns immediately.
2. **Hardware Prefetch Pipeline:** Iterates `[0, nb_rx)` calling `rte_prefetch0(rte_pktmbuf_mtod(rx_pkts[i], void*))` to pull packet payloads into L1-D cache ahead of dispatch.
3. **Deterministic Dispatch & Recycle:** For each `mbuf` in `[0, nb_rx)`:
   - Extracts `EventType* ev = rte_pktmbuf_mtod(mbuf, EventType*)`.
   - Calls `logic_.on_raw_frame(ev, rte_pktmbuf_data_len(mbuf))`. If it returns `false` (`SL_EXPECT_FALSE`), increments `full_drop_count_`.
   - Frees `mbuf` back to the DPDK mempool via `rte_pktmbuf_free(mbuf)`.

## 4. Public API & Signatures
In `namespace slabflux::io`:
```cpp
template <typename EventType, size_t Capacity, typename PipelineLogic>
class alignas(64) dpdk_ingress {
public:
    dpdk_ingress(PipelineLogic& logic, uint16_t port, uint16_t queue);
    SLAB_HOT void poll() noexcept;
};
```
- **`dpdk_ingress(PipelineLogic& logic, uint16_t port, uint16_t queue)`**: Binds the ingress poller to `logic` and the specified DPDK port/queue.
- **`poll() noexcept`**: Polls up to 32 packets from the NIC RX ring, prefetches payloads, dispatches to `logic_.on_raw_frame`, and frees the `rte_mbuf`s.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
