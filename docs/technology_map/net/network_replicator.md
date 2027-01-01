# SlabFlux NET: Network Replicator ([`slabflux/net/network_replicator.hpp`](../../../include/slabflux/net/network_replicator.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Replicating log frames to multiple followers via standard POSIX `send()` syscalls incurs a user-to-kernel syscall transition per follower and copies the frame payload into kernel socket buffers (`sk_buff`) for every replica. Under high-throughput fan-out, those repeated syscalls and memory copies add tail-latency jitter and saturate CPU cycles, while dynamic follower containers (`std::vector`) risk heap allocations on the replication path.
- **What It Is For & Where It Fits:** `network_replicator` provides a lightweight, fixed-capacity (up to `MAX_REPLICAS = 32`) zero-copy fan-out engine over Linux `io_uring`. It accepts `wire_frame_lsn<Payload>*` pointers from upstream log producers and directly appends `io_uring_prep_send_zc` submission queue entries (SQEs) into a caller-managed `io_uring` ring, allowing the NIC/kernel to DMA directly from the caller's frame memory. Use it when a single-threaded or ring-owning producer needs low-jitter, zero-copy replication to up to 32 followers without quorum state tracking.

## 1. Architectural Overview
Namespace: `slabflux::net` (brings `slabflux::core` into scope via `using namespace slabflux::core;`)

`network_replicator.hpp` implements zero-copy log scattering across replica followers using Linux `io_uring`. Rather than invoking blocking `send()` syscalls or copying payloads into socket buffers, it enqueues `io_uring_prep_send_zc` submission queue entries (SQEs) directly against a caller-supplied `io_uring` ring.

## 2. Data Structures & Memory Layout
`template<typename Payload> class network_replicator`:

| Member | Type | Value / Purpose |
| :--- | :--- | :--- |
| `MAX_REPLICAS` | `static constexpr size_t` | `32` — fixed compile-time replica limit for zero-allocation tracking |
| `follower_fds_` | `std::array<int, MAX_REPLICAS>` | Flat array of follower file descriptors |
| `follower_count_` | `size_t` | `0` — number of registered follower descriptors |
| `ring_` | `io_uring*` | Non-owning pointer to the `io_uring` instance |

## 3. Algorithms & Invariants
- **Follower Registration (`add_follower`)**: Appends `fd` to `follower_fds_` if `follower_count_ < MAX_REPLICAS`; silently ignores additions once `MAX_REPLICAS` is reached.
- **Zero-Copy Scatter (`scatter`)**:
  1. Iterates `i` from `0` to `follower_count_ - 1`.
  2. Reads `sq_tail = ring_->sq.sqe_tail` and `sq_mask = *ring_->sq.kring_mask`.
  3. Acquires `sqe = &ring_->sq.sqes[sq_tail & sq_mask]`.
  4. Prepares a zero-copy send operation with `io_uring_prep_send_zc(sqe, fd, frame, sizeof(*frame), MSG_NOSIGNAL, 0)` using raw file descriptors (`IOSQE_FIXED_FILE` is intentionally not set).
  5. Advances `ring_->sq.sqe_tail++` in `O(1)`.
- **Lifetime & Submission Invariant**: `frame` must remain valid in RAM until the kernel completes the zero-copy send, and the caller is responsible for submitting/reaping the `io_uring` ring.

## 4. Public API & Signatures
```cpp
namespace slabflux::net {

template<typename Payload>
class network_replicator {
public:
    explicit network_replicator(io_uring* ring);
    void add_follower(int fd) noexcept;
    inline void scatter(const wire_frame_lsn<Payload>* frame) noexcept;
};

}
```

## 5. Internal Dependencies
- [`slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp) — Provides `wire_frame_lsn<Payload>`.
- [`slabflux/hft/zero_copy_egress.hpp`](../../../include/slabflux/hft/zero_copy_egress.hpp) — Provides `io_uring` / zero-copy egress definitions.
