# Foundation: dpdk_egress.hpp

**Header:** [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)

## 1. Theoretical & Hardware Foundation
`dpdk_egress` implements zero-copy burst transmission from a Slab memory pool to a DPDK TX queue:

- **External Buffer Zero-Copy (`rte_pktmbuf_attach_extbuf`)**: Instead of copying `EventType` payloads into `rte_mbuf` buffers, `dpdk_egress` allocates a bulk batch of empty `rte_mbuf` descriptors (`rte_pktmbuf_alloc_bulk`) and attaches each `rte_mbuf` directly to the underlying Slab slot address (`slot_addr`) with `rte_iova_t` mapping.
- **Per-Slot Reclamation Metadata (`slot_meta`)**: A pre-allocated array of `Capacity` `slot_meta` entries pairs each Slab slot index (`mem_pool_.get_index(raw_packet) % Capacity`) with its own `rte_mbuf_ext_shared_info` and `slab_free_callback`. When the NIC completes DMA and frees the `rte_mbuf`, DPDK invokes `slab_free_callback`, which returns the slot to `mem_pool_->release(...)`.
- **Wire-Protocol Payload Slicing**: Using C++20 `if constexpr (requires { raw_packet->data; raw_packet->payload_length; })`, `poll()` automatically slices payload offset (`data_off`) and length (`data_len`, `pkt_len`) for wire-protocol frames while preserving the base `slot_addr` for reclamation.
- **Batch Reversion on Pool Exhaustion**: If `rte_pktmbuf_alloc_bulk` fails, `poll()` reverts the popped batch via `tx_conduit_.revert_batch(batch, count)` (when supported by `ConduitType`) to preserve FIFO ordering.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)
- **Namespace**: `slabflux::io`
- **Verified Symbols & Invariants**:
  - `template <typename EventType, size_t Capacity, typename ConduitType, typename PoolType> class alignas(64) dpdk_egress`:
    - `struct slot_meta`: Holds `rte_mbuf_ext_shared_info shinfo`, `PoolType* pool`, and `std::atomic<uint16_t> ref_count{0}`.
    - `slab_free_callback(void* addr, void* opaque) noexcept`: Recovers `slot_meta*` from `opaque` and calls `sm_ptr->pool->release(static_cast<EventType*>(addr))`.
    - `poll() noexcept`: Pops up to 32 `EventType*` items from `tx_conduit_`, bulk-allocates `rte_mbuf`s, increments `rte_mbuf_ext_refcnt_update(&sm.shinfo, 1)`, attaches buffers via `rte_pktmbuf_attach_extbuf`, transmits via `rte_eth_tx_burst(port_id_, queue_id_, tx_pkts, valid_count)`, and frees any unsent `rte_mbuf`s via `rte_pktmbuf_free`.

## 3. References
1. **Linux Foundation**. *Data Plane Development Kit (DPDK) Programmer's Guide* (External `rte_mbuf` buffers and `rte_eth_tx_burst`).
