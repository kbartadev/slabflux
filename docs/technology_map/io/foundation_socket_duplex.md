# Foundation: socket_duplex.hpp

**Header:** [`include/slabflux/io/socket_duplex.hpp`](../../../include/slabflux/io/socket_duplex.hpp)

## 1. Theoretical & Hardware Foundation

- **Syscall Amortization via Vectorized Socket I/O:** Standard POSIX `recv()` and `send()` incur a user-to-kernel context switch per packet. `socket_duplex` amortizes this cost by batching up to `BATCH_SIZE = 32` datagrams/frames per `::recvmmsg` and `::sendmmsg` system call using `MSG_DONTWAIT` non-blocking semantics.
- **Pre-Allocated Scatter-Gather Descriptors:** `rx_msgs_`, `rx_iovs_`, `tx_msgs_`, and `tx_iovs_` are pre-allocated as member arrays and wired once in the constructor (`msg_hdr.msg_iov = &..._iovs_[i]`, `msg_iovlen = 1`), avoiding repeated stack initialization of `mmsghdr` linkage on every poll.
- **Pool-Backed Buffer Lifecycle:** Ingress pre-allocates a batch of `EventType*` buffers from `in_pool_`, receives directly into those buffers, dispatches each received frame to `logic_.on_raw_frame(...)`, and returns all allocated buffers to `in_pool_` after the burst. Egress pops from `out_conduit_`, transmits via `::sendmmsg`, and returns buffers to `out_pool_`.

## 2. Grounding in Codebase

- **Verified Header:** [`include/slabflux/io/socket_duplex.hpp`](../../../include/slabflux/io/socket_duplex.hpp) (namespace `slabflux::io`)
- **Verified Symbols & Invariants:**
  - `template <typename EventType, typename PipelineLogic, typename InboundPool, typename OutboundConduit, typename OutboundPool> class alignas(64) socket_duplex`:
    - `BATCH_SIZE = 32`; `alignas(64) uint64_t ingress_drops_{0}`.
    - `poll()` (`SLAB_HOT`):
      - **Ingress:** acquires up to `BATCH_SIZE` buffers from `in_pool_` (`make_batch` if available, else `make_raw`), invokes `::recvmmsg(fd_, rx_msgs_, allocated, MSG_DONTWAIT, nullptr)`, calls `logic_.on_raw_frame(rx_batch[i], rx_msgs_[i].msg_len)` for `i < received` (incrementing `ingress_drops_` on `false`), and releases all `allocated` buffers via `release_batch` or `release`.
      - **Egress:** pops up to `BATCH_SIZE` items via `out_conduit_.pop_batch(tx_batch, BATCH_SIZE)`, calls `::sendmmsg(fd_, tx_msgs_, tx_count, MSG_DONTWAIT)`, and releases `tx_batch` back to `out_pool_` via `release_batch` or `release`.
    - `get_fd() const noexcept` and `get_ingress_drops() const noexcept`.

## 3. References

1. **Stevens, W. R.** *UNIX Network Programming, Volume 1: The Sockets Networking API*. Addison-Wesley. (Non-blocking POSIX socket semantics and `MSG_DONTWAIT`).
