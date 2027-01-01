# SlabFlux Net: Networked Replicator ([`slabflux/net/networked_replicator.hpp`](../../../include/slabflux/net/networked_replicator.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Naive replication loops that call blocking `send()` per follower suffer from per-syscall overhead, kernel socket-buffer copies, and head-of-line stalling. In addition, tracking per-follower match indices (`matched_lsn`) and quorum state in adjacent memory without cache-line isolation causes false sharing across threads polling or updating consensus progress.
- **What It Is For & Where It Fits:** `networked_replicator` implements SlabFlux's zero-copy log scattering ("Truth Scattering") with cache-line-isolated peer and quorum structures (`peer_link` and `quorum_matrix`). Upstream components such as `delta_broadcaster` use it to broadcast `wire_frame_lsn<Payload>` frames across up to 16 follower descriptors by staging `io_uring_prep_send_zc` SQEs directly into an `io_uring` submission ring in $O(1)$ per peer. Use it when replication requires zero-copy `io_uring` fan-out paired with per-peer `matched_lsn` tracking and wait-free quorum state (`coordination_gate` and `consensus_bitmask`).

## 1. Architectural Overview
**Namespace:** `slabflux::net`

`networked_replicator` implements zero-copy log scattering for SlabFlux replication ("Truth Scattering"), ensuring every replica receives the exact same bitstream. It maintains a fixed-size peer array of up to 16 follower file descriptors and enqueues `io_uring_prep_send_zc` operations directly into the `io_uring` submission queue without dynamic allocation or intermediate socket-buffer copies.

- **Quorum Coordination (`quorum_matrix`):** Provides cache-line-isolated atomic state (`coordination_gate` encoding a `[32-bit Generation Epoch | 32-bit Sanctified Horizon]` and `consensus_bitmask` for wait-free quorum verification).
- **Execution Model:** $O(1)$ SQE ring-tail bump per active peer (`scatter`), `noexcept`. Note that `scatter()` stages SQEs directly into `ring_->sq.sqes` and increments `ring_->sq.sqe_tail` without calling `io_uring_submit` internally.

## 2. Data Structures, Memory Layout & Alignment

### `struct alignas(slabflux::core::CACHE_LINE_SIZE) quorum_matrix`
| Field | Type | Default | Description |
|---|---|---|---|
| `coordination_gate` | `alignas(CACHE_LINE_SIZE) std::atomic<uint64_t>` | `0` | Packed `[32-bit Generation Epoch \| 32-bit Sanctified Horizon]` atomic gate. |
| `consensus_bitmask` | `alignas(CACHE_LINE_SIZE) std::atomic<uint64_t>` | `0` | Participation bitmask for wait-free quorum verification, on its own cache line. |

### `template<typename Payload> class alignas(slabflux::core::CACHE_LINE_SIZE) networked_replicator`

#### Private Nested Struct: `struct alignas(slabflux::core::CACHE_LINE_SIZE) peer_link`
| Field | Type | Default | Description |
|---|---|---|---|
| `fd` | `int` | `-1` | Raw socket file descriptor for the follower peer. |
| `matched_lsn` | `uint64_t` | `0` | Highest LSN acknowledged/matched by this peer. |

#### Class Members
| Member | Type | Default | Description |
|---|---|---|---|
| `peers_` | `std::array<peer_link, 16>` | — | Fixed-size peer matrix supporting up to 16 followers. |
| `active_peer_count_` | `size_t` | `0` | Number of registered followers in `peers_`. |
| `consensus_state_` | `quorum_matrix` | — | Embedded quorum state. |
| `ring_` | `io_uring*` | — | Pointer to the `io_uring` instance used for zero-copy sends. |

## 3. Algorithms, Concurrency & Invariants

1. **Follower Registration (`add_follower`):**
   - Appends `fd` into `peers_[active_peer_count_++]` if `active_peer_count_ < 16`. Additional followers beyond 16 are silently ignored.

2. **Zero-Copy Scattering (`scatter`):**
   - Iterates `i` from `0` to `active_peer_count_ - 1`; skips any slot where `fd < 0`.
   - Reads `sq_tail = ring_->sq.sqe_tail` and `sq_mask = *ring_->sq.kring_mask` to index `&ring_->sq.sqes[sq_tail & sq_mask]`.
   - Calls `io_uring_prep_send_zc(sqe, fd, frame, sizeof(*frame), MSG_NOSIGNAL, 0)` (using raw `fd` without `IOSQE_FIXED_FILE`).
   - Increments `ring_->sq.sqe_tail++` directly for $O(1)$ SQE staging.

## 4. Public API & Signatures
```cpp
struct alignas(slabflux::core::CACHE_LINE_SIZE) quorum_matrix {
    alignas(slabflux::core::CACHE_LINE_SIZE) std::atomic<uint64_t> coordination_gate{0};
    alignas(slabflux::core::CACHE_LINE_SIZE) std::atomic<uint64_t> consensus_bitmask{0};
};

template<typename Payload>
class alignas(slabflux::core::CACHE_LINE_SIZE) networked_replicator {
public:
    explicit networked_replicator(io_uring* ring);

    void add_follower(int fd);
    inline void scatter(const wire_frame_lsn<Payload>* frame) noexcept;
};
```
- **`networked_replicator(ring)`**: Stores the `io_uring*` pointer.
- **`add_follower(fd)`**: Registers a follower socket descriptor (up to 16 peers).
- **`scatter(frame)`**: Enqueues zero-copy `send_zc` SQEs for `frame` across all active followers. Marked `noexcept`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/hft/zero_copy_egress.hpp`](../../../include/slabflux/hft/zero_copy_egress.hpp)
- [`slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp) (included via `../core/wire_frame_lsn.hpp`)
