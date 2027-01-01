# SlabFlux Cluster: Causal Mesh Router ([`slabflux/cluster/causal_mesh.hpp`](../../../include/slabflux/cluster/causal_mesh.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard distributed replication stacks serialize structs into heap-allocated byte buffers, copy payloads across kernel socket boundaries, and rely on locks or synchronized wall-clock timestamps for ordering—introducing serialization CPU overhead, allocator jitter, kernel-stack copies, and clock-skew anomalies on the critical path.
- **What It Is For & Where It Fits:** `slabflux::cluster::causal_mesh_router` stamps POD events (`CausalEventPayload`) with a lock-free hardware-fused Hybrid Logical Clock (`__rdtsc()` + `logical_seq_`) and transfers `slabflux::core::managed_data` ownership directly into outgoing TX conduits (such as `io_uring` TX rings) without serialization or copies. Use it when replicating causal state or broadcasting snapshots across up to `MaxPeers` cluster nodes.

## 1. Architectural Overview
`slabflux::cluster::causal_mesh_router` implements zero-copy, POD-exact causal event replication across up to `MaxPeers` (default `32`) peer TX conduits using a hardware-fused Hybrid Logical Clock (HLC).

- **Namespace**: `slabflux::cluster`
- **Execution & Memory Model**: No serialization is performed; POD event structures travel bit-exactly over lock-free outgoing network pipes (e.g., `io_uring` TX rings) for zero-copy DMA transmission. Peer pipe pointers are stored in a flat, L1-friendly `std::array`.
- **Concurrency Model**: Lock-free HLC timestamping using `std::atomic<uint64_t>` and `std::atomic<uint32_t>` isolated on separate cache lines (`alignas(slabflux::core::CACHE_LINE_SIZE)`), combined with lock-free `push()` into target conduits and RAII ownership transfer via `slabflux::core::managed_data`.

## 2. Data Structures, Memory Layout & Alignment

### `CausalEventPayload` Concept
Enforces the structural contract for causal graph propagation on any payload type `T`:
- `{ p.causal_ts } -> std::convertible_to<uint64_t&>`
- `{ p.origin_node_id } -> std::convertible_to<uint16_t&>`

### `causal_header`
16-byte aligned network causal header:
- `alignas(16)`
- `uint64_t causal_ts` — HFT Hybrid Logical Clock (`TSC + Seq`).
- `uint16_t origin_node_id` — Physical sender node identifier.
- `uint16_t payload_size` — Byte count for DMA transfer.
- `uint32_t _pad` — Explicit padding to maintain 16-byte alignment and deterministic CRC hashing.

### `causal_mesh_router<ConduitType, size_t MaxPeers = 32>`
- `std::array<ConduitType*, MaxPeers> peer_tx_pipes_{ nullptr }` — Flat array of registered outgoing TX pipe pointers.
- `alignas(slabflux::core::CACHE_LINE_SIZE) std::atomic<uint64_t> last_tsc_{ 0 }` — Last observed hardware Time Stamp Counter (`__rdtsc()`).
- `alignas(slabflux::core::CACHE_LINE_SIZE) std::atomic<uint32_t> logical_seq_{ 0 }` — Monotonic fallback logical sequence counter when `current_tsc <= last_tsc_`.

## 3. Algorithms, Concurrency & Invariants
- **Hybrid Logical Clock (HLC) Generation**:
  - Reads `current_tsc = __rdtsc()` and `last = last_tsc_.load(std::memory_order_relaxed)`.
  - **Fast path (`SL_EXPECT_TRUE(current_tsc > last)`)**: Updates `last_tsc_` to `current_tsc` (`memory_order_relaxed`), resets `logical_seq_` to `0` (`memory_order_relaxed`), and packs `causal_token = (current_tsc << 16)`.
  - **Fallback path (`current_tsc <= last`)**:
    - In `replicate()`: computes `jitter = static_cast<uint32_t>(current_tsc & 0xF)`, atomically increments `logical_seq_` via `fetch_add(jitter + 1, std::memory_order_relaxed)`, and packs `causal_token = (last << 16) | ((seq ^ 0xA5A5) & 0xFFFF)`.
    - In `blast_to_all()`: atomically increments `logical_seq_` via `fetch_add(1, std::memory_order_relaxed)` and packs `causal_token = (last << 16) | (seq & 0xFFFF)`.
- **Causal Metadata Stamping**: Assigns `ev->causal_ts = causal_token`, `ev->origin_node_id = 0`, `ev->payload_size = static_cast<uint16_t>(sizeof(EventPayload))`, and `ev->_pad = 0`.
- **Zero-Copy Ownership Transfer**:
  - In `replicate()`: if `target_peer >= MaxPeers` or `peer_tx_pipes_[target_peer]` is null (`[[unlikely]]`), returns immediately without pushing. Otherwise calls `peer_tx_pipes_[target_peer]->push(ev.get())`; on success (`[[likely]]`), calls `ev.release()` so the RAII `managed_data` handle relinquishes ownership to the DMA/conduit consumer. On backpressure (`push` returns `false`), `ev` retains ownership and is returned/reclaimed via RAII.
  - In `blast_to_all()`: computes a single `causal_token` for the broadcast, then iterates over `0 .. MaxPeers - 1`. For each non-null pipe, allocates a dedicated copy via `pool.template make<EventPayload>(state_snapshot)` (required so each pipe owns an independent RAII instance), stamps the causal fields, pushes `ev.get()`, and calls `ev.release()` on success.

## 4. Public API & Signatures
- `template <typename T> concept CausalEventPayload`
- `struct alignas(16) causal_header`
- `template <typename ConduitType, size_t MaxPeers = 32> class causal_mesh_router`
  - `void bind_peer(uint16_t peer_id, ConduitType& tx_pipe) noexcept`
  - `template <typename EventPayload, typename Pool> requires CausalEventPayload<EventPayload> [[gnu::always_inline]] inline void replicate(slabflux::core::managed_data<EventPayload, Pool>& ev, uint16_t target_peer) noexcept`
  - `template <typename EventPayload, std::size_t PoolCapacity> requires CausalEventPayload<EventPayload> inline void blast_to_all(slabflux::core::pool<EventPayload, PoolCapacity>& pool, const EventPayload& state_snapshot) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp)
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
