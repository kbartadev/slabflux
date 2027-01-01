# Blueprint: causal_mesh.hpp

**Header:** [`include/slabflux/cluster/causal_mesh.hpp`](../../../include/slabflux/cluster/causal_mesh.hpp)

## 1. Architectural Role
Provides zero-copy, causal-ordered event replication across distributed cluster nodes. Rather than serializing payloads or buffering out-of-order frames, `causal_mesh.hpp` stamps POD event payloads with a hardware-fused Hybrid Logical Clock (HLC) timestamp and pushes raw pointers directly into per-peer lock-free Tx conduits (e.g., `io_uring` Tx rings).

## 2. Core Components & API Quick-Reference

- **`CausalEventPayload` concept**:
  - Requires `p.causal_ts` (`std::convertible_to<uint64_t&>`) and `p.origin_node_id` (`std::convertible_to<uint16_t&>`).
- **`struct alignas(16) causal_header`**:
  - `uint64_t causal_ts` — Hybrid Logical Clock token (`(tsc << 16) | seq_low16`).
  - `uint16_t origin_node_id` — Originating node identifier.
  - `uint16_t payload_size` — Byte size for DMA transfer.
  - `uint32_t _pad` — 16-byte alignment padding.
- **`template <typename ConduitType, size_t MaxPeers = 32> class causal_mesh_router`**:
  - `void bind_peer(uint16_t peer_id, ConduitType& tx_pipe) noexcept` — Registers a peer's outgoing conduit (`peer_id < MaxPeers`).
  - `template <typename EventPayload, typename Pool> requires CausalEventPayload<EventPayload> void replicate(slabflux::core::managed_data<EventPayload, Pool>& ev, uint16_t target_peer) noexcept` — Generates an HLC token via `__rdtsc()`, populates `causal_ts`, `origin_node_id` (`0`), `payload_size`, and `_pad` (`0`), pushes `ev.get()` to `peer_tx_pipes_[target_peer]`, and calls `ev.release()` on success.
  - `template <typename EventPayload, std::size_t PoolCapacity> requires CausalEventPayload<EventPayload> void blast_to_all(slabflux::core::pool<EventPayload, PoolCapacity>& pool, const EventPayload& state_snapshot) noexcept` — Generates a single HLC token, allocates one `pool.make<EventPayload>(state_snapshot)` copy per bound peer, stamps metadata, and pushes to each peer's Tx conduit.

## 3. Integration & Constraints
- **Cache-Line Isolation**: `last_tsc_` (`std::atomic<uint64_t>`) and `logical_seq_` (`std::atomic<uint32_t>`) are each aligned to `slabflux::core::CACHE_LINE_SIZE` (`alignas`) to prevent false sharing.
- **HLC Fallback**: When `__rdtsc() <= last_tsc_`, `logical_seq_` is incremented atomically and mixed into the lower 16 bits of `causal_ts` (`(last << 16) | ((seq ^ 0xA5A5) & 0xFFFF)` in `replicate`, `(last << 16) | (seq & 0xFFFF)` in `blast_to_all`).
- **Backpressure**: If `push()` returns `false` (Tx conduit full), ownership is not released from `managed_data` (in `replicate`) and no blocking occurs.
- **Header**: [`include/slabflux/cluster/causal_mesh.hpp`](../../../include/slabflux/cluster/causal_mesh.hpp)
