# Blueprint: LSN Engine

## 1. Architectural Role
The Log Sequence Number (LSN) Engine establishes a lock-free global event ordering and committed-horizon tracking mechanism across cores and cluster nodes. It pairs O(1) atomic LSN reservation (`sf_node_ctx` / `sequence_generator`) with cache-line-aligned wire envelopes (`wire_frame_lsn`) and non-blocking progress heartbeats (`lsn_heartbeat`).

## 2. Core Components & API Quick-Reference

### Global LSN Engine & Node Context ([`sf_node_ctx.hpp`](../../../include/slabflux/core/sf_node_ctx.hpp))
- **`struct alignas(64) slabflux::core::sf_node_ctx`**:
  - Fields: `std::atomic<uint64_t> current_lsn{0}`, `std::atomic<uint64_t> committed_lsn{0}`, `std::array<slabflux::os::socket_t, 256> peer_fds` (initialized to `SLAB_INVALID_SOCKET`), `std::array<int, 256> worker_cores` (initialized to `-1`).
  - `uint64_t reserve_next() noexcept` — Atomically reserves the next LSN via `current_lsn.fetch_add(1, std::memory_order_acq_rel)`.
  - `bool should_broadcast(uint64_t lsn) const noexcept` — Returns `(lsn & 0x3F) == 0` (every 64th event).
  - `void commit(uint64_t lsn) noexcept` — Updates `committed_lsn` with `std::memory_order_release`.
  - `uint64_t horizon() const noexcept` — Reads `committed_lsn` with `std::memory_order_acquire`.
  - `slabflux::os::socket_t get_peer_fd(uint32_t node_id) const noexcept` — Returns peer socket or `SLAB_INVALID_SOCKET` if `node_id >= 256`.
  - `void register_active_worker(uint32_t worker_id, int cpu_id) noexcept` — Records worker CPU affinity for `worker_id < 256`.

### Standalone Sequence Generator ([`sequence_generator.hpp`](../../../include/slabflux/core/sequence_generator.hpp))
- **`class alignas(64) slabflux::core::sequence_generator`**:
  - `explicit sequence_generator(uint64_t initial = 0) noexcept`
  - `[[nodiscard]] uint64_t next() noexcept` — Returns `current_.fetch_add(1, std::memory_order_relaxed) + 1`.
  - `[[nodiscard]] uint64_t current() const noexcept` — Returns `current_.load(std::memory_order_acquire)`.

### Wire Envelope ([`wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp))
- **`template<typename T> struct alignas(CACHE_LINE_SIZE) slabflux::core::wire_frame_lsn`**:
  - Requires `std::is_trivially_copyable_v<T>`.
  - Fields: `uint32_t cluster_id`, `uint16_t type_id`, `uint16_t reserved_pad`, `uint64_t lsn`, `T payload`.

### LSN Heartbeat ([`lsn_heartbeat.hpp`](../../../include/slabflux/sys/lsn_heartbeat.hpp))
- **`struct alignas(64) slabflux::sys::lsn_heartbeat`**: `current_lsn`, `state_hash`, `last_tsc` (`std::atomic<uint64_t>`).
- **`inline void publish_progress(lsn_heartbeat& hb, uint64_t lsn, uint64_t hash) noexcept`**: Stores `lsn` and `hash` (`relaxed`) and `__rdtsc()` (`release`).

## 3. Integration & Constraints
- **Cache-line alignment**: `sf_node_ctx`, `sequence_generator`, `wire_frame_lsn<T>`, and `lsn_heartbeat` are all 64-byte (`CACHE_LINE_SIZE`) aligned.
- **POD payload invariant**: `wire_frame_lsn<T>` enforces `std::is_trivially_copyable_v<T>` via `static_assert` for zero-copy SHM/journal binary parity.
- **Related headers**:
  - [`include/slabflux/core/sf_node_ctx.hpp`](../../../include/slabflux/core/sf_node_ctx.hpp)
  - [`include/slabflux/core/sequence_generator.hpp`](../../../include/slabflux/core/sequence_generator.hpp)
  - [`include/slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)
  - [`include/slabflux/sys/lsn_heartbeat.hpp`](../../../include/slabflux/sys/lsn_heartbeat.hpp)
