# SlabFlux I/O: dpdk_egress ([`slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Transmitting packets through the OS kernel socket stack incurs syscall overhead, `sk_buff` allocations, and payload copies between user-space buffers and kernel buffers. Even naive DPDK transmit loops copy payloads into `rte_mbuf`s or drop/reorder frames when `rte_mbuf` allocation fails.
- **What It Is For & Where It Fits:** `slabflux::io::dpdk_egress` is the dedicated NIC transmit stage running on a core-pinned egress thread. It pops `EventType*` batches from an upstream `ConduitType`, attaches `rte_mbuf` external buffer descriptors directly to existing `PoolType` slab slots (`rte_pktmbuf_attach_extbuf`), submits bursts via `rte_eth_tx_burst`, and returns slots to `PoolType` via `slab_free_callback` when the NIC PMD completes transmission. Use it as the outbound DPDK NIC sink for zero-copy transmission of slab-allocated events.

## 1. Architectural Overview
`slabflux::io::dpdk_egress` governs high-velocity, zero-copy Ethernet frame transmission directly to a DPDK NIC transmit queue, bypassing the OS networking stack.

- **Execution & Concurrency Model:** Runs `poll()` on a dedicated egress thread bound to a `(port_id, queue_id)` pair. Consumes batches of `EventType*` pointers from a conduit (`ConduitType`), attaches them as external buffers to DPDK `rte_mbuf` descriptors, and transmits them via `rte_eth_tx_burst`.
- **Memory Model:** Eliminates payload copying by attaching `rte_mbuf` descriptors directly to existing slab memory slots (`rte_pktmbuf_attach_extbuf`) and returning slots to `PoolType` via `slab_free_callback` when the NIC PMD frees the `rte_mbuf`.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename EventType, size_t Capacity, typename ConduitType, typename PoolType> class alignas(64) dpdk_egress`
Class-level 64-byte alignment (`alignas(64)`).

Private nested struct:
- **`struct slot_meta`**: Per-slot sovereignty wrapper for `rte_mbuf` external buffer tracking:
  - `rte_mbuf_ext_shared_info shinfo` — DPDK external buffer shared metadata (`free_cb` and `fcb_opaque`).
  - `PoolType* pool` — Pointer to the owning slab pool for release on TX completion.
  - `std::atomic<uint16_t> ref_count{0}` — Atomic slot in-flight reference count.

Private fields:
- `ConduitType& tx_conduit_` — Outbound conduit supplying `EventType*` batches.
- `PoolType& mem_pool_` — Slab memory pool owning the outbound `EventType` slots.
- `rte_mempool* mbuf_pool_` — DPDK `rte_mbuf` descriptor pool.
- `uint16_t port_id_` — DPDK Ethernet port identifier.
- `uint16_t queue_id_` — DPDK TX queue index.
- `std::unique_ptr<slot_meta[]> slot_meta_` — Pre-allocated array of `Capacity` `slot_meta` entries initialized at construction.

## 3. Algorithms, Concurrency & Invariants
- **Initialization:** Allocates `slot_meta_[Capacity]` and configures each `shinfo.free_cb = slab_free_callback`, `shinfo.fcb_opaque = &slot_meta_[i]`, `pool = &mem_pool_`, and `rte_mbuf_ext_refcnt_set(&slot_meta_[i].shinfo, 0)`.
- **Zero-Copy Burst Transmission (`poll`):**
  1. Returns immediately if `!mbuf_pool_` (`SL_EXPECT_FALSE`).
  2. Pops up to 32 `EventType*` pointers into `alignas(64) EventType* batch[32]` via `tx_conduit_.pop_batch(batch, 32)`. Returns immediately if `count == 0` (`SL_EXPECT_TRUE`).
  3. Bulk-allocates `count` `rte_mbuf*` descriptors via `rte_pktmbuf_alloc_bulk(mbuf_pool_, tx_pkts, static_cast<unsigned>(count))`. If allocation fails (`!= 0`), reverts the batch via `tx_conduit_.revert_batch(batch, count)` (if supported by `if constexpr (requires { tx_conduit_.revert_batch(batch, count); })`) to preserve FIFO integrity, and returns.
  4. For each non-null `raw_packet` in `batch`:
     - Computes `data_ptr` and `payload_len`: if `EventType` provides `.data` and `.payload_length` (`if constexpr (requires { raw_packet->data; raw_packet->payload_length; })`), attaches only the payload slice; otherwise attaches the full `sizeof(EventType)` slot.
     - Computes `data_offset = data_ptr - slot_addr`.
     - Resolves `pool_idx = mem_pool_.get_index(raw_packet)` and indexes `slot_meta_[pool_idx % Capacity]`, incrementing `sm.shinfo` refcount via `rte_mbuf_ext_refcnt_update(&sm.shinfo, 1)`.
     - Calls `rte_pktmbuf_attach_extbuf(tx_pkts[i], slot_addr, reinterpret_cast<rte_iova_t>(slot_addr), sizeof(EventType), &sm.shinfo)` and sets `data_off`, `data_len`, and `pkt_len`.
  5. Submits `valid_count` packets via `rte_eth_tx_burst(port_id_, queue_id_, tx_pkts, valid_count)`. Any unsent tail packets (`i` in `[sent, valid_count)`) are freed with `rte_pktmbuf_free(tx_pkts[i])`, which triggers `slab_free_callback` to release the underlying slab slots.
- **External Buffer Release (`slab_free_callback`):** Casts `opaque` to `slot_meta*` and returns `static_cast<EventType*>(addr)` to `sm_ptr->pool->release(...)`.

## 4. Public API & Signatures
In `namespace slabflux::io`:
```cpp
template <typename EventType, size_t Capacity, typename ConduitType, typename PoolType>
class alignas(64) dpdk_egress {
public:
    explicit dpdk_egress(ConduitType& tx_conduit, PoolType& pool, rte_mempool* mbuf_pool, uint16_t port, uint16_t queue) noexcept;
    ~dpdk_egress() noexcept = default;

    SLAB_HOT void poll() noexcept;
};
```
- **`dpdk_egress(...) noexcept`**: Binds conduit, slab pool, DPDK mbuf pool, port, and queue, and pre-initializes `Capacity` `slot_meta` descriptors.
- **`poll() noexcept`**: Dequeues up to 32 outbound events, attaches them zero-copy to `rte_mbuf`s, and transmits via `rte_eth_tx_burst`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
