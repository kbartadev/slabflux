# SlabFlux I/O: DPDK Core (`slabflux/io/dpdk.hpp`)

> **Header status:** Umbrella doc: no single `slabflux/io/dpdk.hpp` exists in `include/`; concrete headers are [`slabflux/io/dpdk_ingress.hpp`](../../../include/slabflux/io/dpdk_ingress.hpp), [`slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp), and [`slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp).

## Background & Purpose
- **Why It Exists (The Problem):** Standard OS kernel networking (`read`/`write` or `recv`/`send` syscalls, hardware interrupts, `sk_buff` heap allocations, kernel-to-user-space payload copies, and socket lock contention) introduces microsecond-scale tail-latency jitter and CPU overhead that prevent line-rate packet processing.
- **What It Is For & Where It Fits:** This umbrella subsystem in `slabflux::io` provides kernel-bypassed, poll-mode Ethernet I/O over DPDK-bound NICs. It connects user-space NIC DMA rings directly to SlabFlux's core-pinned ingress pollers ([`dpdk_ingress.hpp`](../../../include/slabflux/io/dpdk_ingress.hpp)) and zero-copy slab-backed egress transmitters ([`dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)). Use this subsystem when deploying SlabFlux on DPDK NICs for deterministic, low-latency packet I/O.

## 1. Architectural Overview
The DPDK I/O subsystem in `namespace slabflux::io` provides kernel-bypassed, poll-mode Ethernet reception and transmission using DPDK (`rte_ethdev.h`, `rte_mbuf.h`, `rte_prefetch.h`).

- **Execution & Concurrency Model:** Zero-syscall, zero-interrupt poll-mode execution (`SLAB_HOT void poll() noexcept`) intended for dedicated, core-pinned I/O threads operating on a single `(port_id, queue_id)` pair.
- **Memory Model:** Operates directly on DPDK `rte_mbuf` DMA buffers (ingress) or attaches `rte_mbuf` external buffer descriptors (`rte_pktmbuf_attach_extbuf`) directly to SlabFlux slab memory slots (egress), avoiding `sk_buff` allocations and payload copies.
- **See Also:** Detailed per-component documentation in [dpdk_ingress.md](dpdk_ingress.md) and [dpdk_egress.md](dpdk_egress.md).

## 2. Data Structures, Memory Layout & Alignment
From [`slabflux/io/dpdk_ingress.hpp`](../../../include/slabflux/io/dpdk_ingress.hpp):

### `template <typename EventType, size_t Capacity, typename PipelineLogic> class alignas(64) dpdk_ingress`
Cache-line aligned (`alignas(64)`) ingress poller:
- `PipelineLogic& logic_` — Downstream consumer invoked via `on_raw_frame(EventType*, uint16_t)`.
- `uint16_t port_id_` — DPDK Ethernet port identifier.
- `uint16_t queue_id_` — RX queue index on `port_id_`.
- `alignas(64) uint64_t full_drop_count_{0}` — Cache-line-isolated counter incremented when `logic_.on_raw_frame(...)` returns `false`.

## 3. Algorithms, Concurrency & Invariants
In `dpdk_ingress::poll()`:
1. **Burst Fetch:** Calls `rte_eth_rx_burst(port_id_, queue_id_, rx_pkts, 32)` to harvest up to 32 `rte_mbuf*` descriptors from user-space mapped NIC DMA rings. Returns immediately if `nb_rx == 0` (`SL_EXPECT_TRUE`).
2. **L1-D Prefetch Pipeline:** Loops over `[0, nb_rx)` calling `rte_prefetch0(rte_pktmbuf_mtod(rx_pkts[i], void*))` to bring packet headers/payloads into L1 data cache before parsing.
3. **Zero-Copy Dispatch & Recycle:** For each `mbuf`, casts `rte_pktmbuf_mtod(mbuf, EventType*)`, invokes `logic_.on_raw_frame(ev, rte_pktmbuf_data_len(mbuf))`, increments `full_drop_count_` on `false` (`SL_EXPECT_FALSE`), and immediately returns the buffer to DPDK via `rte_pktmbuf_free(mbuf)`.

## 4. Public API & Signatures
In `namespace slabflux::io` (`dpdk_ingress.hpp`):
```cpp
template <typename EventType, size_t Capacity, typename PipelineLogic>
class alignas(64) dpdk_ingress {
public:
    dpdk_ingress(PipelineLogic& logic, uint16_t port, uint16_t queue);
    SLAB_HOT void poll() noexcept;
};
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
