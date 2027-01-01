# Foundation: Sovereign Node Context ([`slabflux/core/sf_node_ctx.hpp`](../../../include/slabflux/core/sf_node_ctx.hpp))

## 1. Theoretical & Hardware Foundation
Deterministic replication and recovery require a single source of truth for Logical Sequence Numbers (LSNs), the committed sequence horizon, and node/worker metadata. `sf_node_ctx` provides a cache-line-aligned (`alignas(64)`) global clock and routing context:

- **Atomic LSN Reservation & Commit Horizon**:
  - `reserve_next()` atomically allocates the next LSN via `current_lsn.fetch_add(1, std::memory_order_acq_rel)`, establishing a release-acquire barrier across cores for payload preparation associated with that sequence number.
  - `commit(uint64_t lsn)` publishes the committed horizon with `committed_lsn.store(lsn, std::memory_order_release)`, and `horizon()` reads it with `committed_lsn.load(std::memory_order_acquire)`.
  - `should_broadcast(uint64_t lsn)` flags every 64th sequence number via `(lsn & 0x3F) == 0`.
- **Fixed-Size Peer & Worker Tables**: Stores `peer_fds` (`std::array<slabflux::os::socket_t, 256>`, initialized to `SLAB_INVALID_SOCKET`) for peer NACK/socket routing and `worker_cores` (`std::array<int, 256>`, initialized to `-1`) for tracking worker CPU affinity bindings.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/sf_node_ctx.hpp`](../../../include/slabflux/core/sf_node_ctx.hpp)
- **Verified Symbols & Invariants**:
  - `struct alignas(64) slabflux::core::sf_node_ctx`
  - `std::atomic<uint64_t> current_lsn{0}` and `std::atomic<uint64_t> committed_lsn{0}`
  - `std::array<slabflux::os::socket_t, 256> peer_fds` and `std::array<int, 256> worker_cores`
  - `reserve_next()`, `should_broadcast(uint64_t)`, `commit(uint64_t)`, `horizon()`, `get_peer_fd(uint32_t node_id)`, `register_active_worker(uint32_t worker_id, int cpu_id)`

## 3. References
1. **Drepper, U.** (2007). *What Every Programmer Should Know About Memory*. Red Hat, Inc.
2. **Lamport, L.** (1978). *Time, Clocks, and the Ordering of Events in a Distributed System*. Communications of the ACM, 21(7), 558-565.
