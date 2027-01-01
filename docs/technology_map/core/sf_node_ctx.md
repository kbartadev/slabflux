# SlabFlux Core: Sovereign Node Context ([`sf_node_ctx.hpp`](../../../include/slabflux/core/sf_node_ctx.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** A distributed or replicated SlabFlux node must coordinate LSN reservation, commit-horizon visibility, periodic replication cadence, peer socket lookup for NACK fulfillment, and worker-to-CPU core registration without heap allocations or lock contention on the hot path. Scattering these fields across separate structures or unaligned memory invites false sharing and bounds-unsafe lookups.
- **What It Is For & Where It Fits:** `slabflux::core::sf_node_ctx` is the shared node coordination context (LSN Engine / Global Clock) in `slabflux::core`. It pairs cache-line-aligned atomic LSN counters (`current_lsn`, `committed_lsn`) with fixed 256-entry lookup tables (`peer_fds` for `slabflux::os::socket_t` and `worker_cores` for CPU affinity), interacting directly with both live execution paths and `replay_saga` during recovery. Engineers use it as the central per-node state handle for reserving LSNs, publishing/reading the committed horizon, and resolving peer sockets or worker core assignments.

## 1. Architectural Overview
`slabflux::core::sf_node_ctx` (the LSN Engine / Global Clock) manages the allocated and committed Logical Sequence Number (LSN) horizon for a SlabFlux node, alongside static lookup tables for peer network sockets and worker CPU core affinity.

It serves as the shared coordination context for LSN reservation, periodic replication cadence checks, commit horizon tracking (used by both live execution and `replay_saga`), and NACK peer socket resolution.

## 2. Data Structures, Memory Layout & Alignment
```cpp
struct alignas(64) sf_node_ctx {
    std::atomic<uint64_t> current_lsn{ 0 };
    std::atomic<uint64_t> committed_lsn{ 0 };

    std::array<slabflux::os::socket_t, 256> peer_fds;
    std::array<int, 256> worker_cores;
    ...
};
```

- **Cache-Line Alignment (`alignas(64)`)**: Aligns `sf_node_ctx` to a 64-byte cache line; `current_lsn` and `committed_lsn` reside at the start of the struct.
- **`current_lsn`**: `std::atomic<uint64_t>` initialized to `0`, tracking the next LSN to be reserved.
- **`committed_lsn`**: `std::atomic<uint64_t>` initialized to `0`, tracking the highest committed LSN (the horizon).
- **`peer_fds`**: Fixed 256-entry `std::array<slabflux::os::socket_t, 256>` mapping `node_id` (`0..255`) to its physical socket descriptor for NACK fulfillment; initialized to `SLAB_INVALID_SOCKET`.
- **`worker_cores`**: Fixed 256-entry `std::array<int, 256>` mapping `worker_id` (`0..255`) to its registered CPU core ID; initialized to `-1`.

## 3. Algorithms, Concurrency & Invariants
### LSN Reservation & Commit Horizon
- **`reserve_next()`**: Calls `current_lsn.fetch_add(1, std::memory_order_acq_rel)`, returning the pre-increment LSN in O(1) time. `acq_rel` ordering ensures the reservation acts as a memory barrier for payload preparation across cores.
- **`should_broadcast(lsn)`**: Evaluates `(lsn & 0x3F) == 0` (bitwise modulo 64), returning `true` on every 64th event (including `0`) to trigger periodic replication.
- **`commit(lsn)`**: Updates `committed_lsn.store(lsn, std::memory_order_release)`, publishing the committed horizon to observer threads.
- **`horizon()`**: Reads `committed_lsn.load(std::memory_order_acquire)`, synchronizing with `commit()`.

### Peer & Worker Tables
- **`get_peer_fd(node_id)`**: Bounds-checked lookup (`node_id < 256`); returns `peer_fds[node_id]` if in range, or `SLAB_INVALID_SOCKET` otherwise.
- **`register_active_worker(worker_id, cpu_id)`**: Bounds-checked write (`worker_id < 256`); records `worker_cores[worker_id] = cpu_id`. No-op if `worker_id >= 256`.
- Note: `peer_fds` and `worker_cores` are non-atomic arrays and assume initialization/registration occurs before concurrent read-only access or under external synchronization.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    struct alignas(64) sf_node_ctx {
        std::atomic<uint64_t> current_lsn{ 0 };
        std::atomic<uint64_t> committed_lsn{ 0 };
        std::array<slabflux::os::socket_t, 256> peer_fds;
        std::array<int, 256> worker_cores;

        sf_node_ctx();

        inline uint64_t reserve_next() noexcept;
        inline bool should_broadcast(uint64_t lsn) const noexcept;
        inline void commit(uint64_t lsn) noexcept;
        inline uint64_t horizon() const noexcept;

        [[nodiscard]] inline slabflux::os::socket_t get_peer_fd(uint32_t node_id) const noexcept;
        inline void register_active_worker(uint32_t worker_id, int cpu_id) noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
