# Blueprint: dpdk_egress.hpp

**Header:** [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)

## 1. Architectural Role

`dpdk_egress` is a zero-copy DPDK transmission engine. It drains outbound `EventType*` batches from a conduit, attaches each Slab-allocated buffer directly to a bulk-allocated `rte_mbuf` via `rte_pktmbuf_attach_extbuf`, and submits the burst to the NIC with `rte_eth_tx_burst`. Upon TX completion, DPDK invokes the per-slot callback to return the buffer to the originating pool.

## 2. Core Components & API Quick-Reference

### `template <typename EventType, size_t Capacity, typename ConduitType, typename PoolType> class alignas(64) dpdk_egress` (`slabflux::io`)
- **Constructor**: `explicit dpdk_egress(ConduitType& tx_conduit, PoolType& pool, rte_mempool* mbuf_pool, uint16_t port, uint16_t queue) noexcept`
  - Pre-allocates `std::make_unique<slot_meta[]>(Capacity)` where each `slot_meta` holds an `rte_mbuf_ext_shared_info` (`free_cb = slab_free_callback`, `fcb_opaque = &slot_meta_[i]`), `PoolType* pool`, and `std::atomic<uint16_t> ref_count{0}`, initializing DPDK extbuf refcnt to `0`.
- **Destructor**: `~dpdk_egress() noexcept = default`
- **Hot-Path Poll**: `SLAB_HOT void poll() noexcept`
  - Returns immediately if `!mbuf_pool_`.
  - Pops up to 32 `EventType*` pointers via `tx_conduit_.pop_batch(batch, 32)`.
  - Bulk-allocates `rte_mbuf* tx_pkts[32]` via `rte_pktmbuf_alloc_bulk`; if allocation fails and `tx_conduit_.revert_batch(batch, count)` is supported, reverts the batch and returns.
  - For each non-null `EventType* raw_packet`:
    - If `raw_packet->data` and `raw_packet->payload_length` exist, sets `data_off = data - slot_addr` and `payload_len = raw_packet->payload_length`; otherwise attaches the full `sizeof(EventType)`.
    - Looks up `pool_idx = mem_pool_.get_index(raw_packet)` (`slot_meta_[pool_idx % Capacity]`), increments `rte_mbuf_ext_refcnt_update(&sm.shinfo, 1)`, and calls `rte_pktmbuf_attach_extbuf(tx_pkts[i], slot_addr, reinterpret_cast<rte_iova_t>(slot_addr), sizeof(EventType), &sm.shinfo)`.
  - Transmits via `rte_eth_tx_burst(port_id_, queue_id_, tx_pkts, valid_count)` and frees any unsent mbufs with `rte_pktmbuf_free`.

## 3. Integration & Constraints

- **Pool Contract**: `PoolType` must implement `uint32_t get_index(EventType*)` and `void release(EventType*)`. `Capacity` should match the pool's slot capacity so `pool_idx % Capacity` maps 1:1 to distinct `slot_meta` entries.
- **IOVA Assumptions**: `rte_pktmbuf_attach_extbuf` passes `reinterpret_cast<rte_iova_t>(slot_addr)` directly, which requires IOVA-as-VA mode (`--iova-mode=va`) or identity-mapped physical/virtual addresses.
- **Batch Bound**: Fixed internal batch size of `32` packets per `poll()` call.
- **Header**: [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)
- **Sibling Docs**: [foundation_dpdk_egress.md](foundation_dpdk_egress.md), [dpdk_egress.md](dpdk_egress.md), [blueprint_dpdk.md](blueprint_dpdk.md)
