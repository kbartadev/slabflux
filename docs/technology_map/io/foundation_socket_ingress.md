# Foundation: socket_ingress.hpp

**Header:** [`include/slabflux/io/socket_ingress.hpp`](../../../include/slabflux/io/socket_ingress.hpp)

## 1. Theoretical & Hardware Foundation

Standard POSIX socket reception via `recv()` or `recvfrom()` incurs one user-kernel context switch per packet, dominating CPU cost on high-rate management or bridging paths. Linux `recvmmsg(2)` amortizes this transition by harvesting up to `VLEN` datagrams in a single system call through an array of `struct mmsghdr` descriptors, each referencing a scatter-gather `struct iovec`.

Even with `recvmmsg(2)`, POSIX socket I/O requires a mandatory kernel-to-user memory copy from the kernel `sk_buff` into user-space buffers. To minimize user-space allocation overhead and cache-line bouncing on the ingress thread, `socket_ingress` pre-allocates target buffers from a bounded pool, aligns hot counters on separate 64-byte cache lines, and performs non-blocking (`MSG_DONTWAIT`) batched reads.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/socket_ingress.hpp`](../../../include/slabflux/io/socket_ingress.hpp)
- **Namespace:** `slabflux::io`
- **Primary Symbol:** `template <typename EventType, typename PipelineLogic, typename PoolType> class alignas(64) socket_ingress`
- **Key Invariants & Implementation Details:**
  - **Cache-Line Layout:** Both `socket_ingress` and its `drop_count_` member are `alignas(64)` to prevent false sharing.
  - **Batched Vector Syscall:** Maintains fixed arrays `struct mmsghdr msgs_[32]` and `struct iovec iovs_[32]`, wired in the constructor (`msg_iovlen = 1`).
  - **Hot-Path Polling (`SLAB_HOT void poll() noexcept`):**
    - Acquires up to 32 `EventType*` buffers from `pool_` via `pool_.make_batch(batch, 32)` (when supported) or `pool_.make_raw()`.
    - Binds each `iovs_[i]` to `batch[i]` with length `sizeof(EventType)` and invokes `::recvmmsg(fd_, msgs_, static_cast<unsigned int>(allocated), MSG_DONTWAIT, nullptr)`.
    - Dispatches each received packet via `logic_.on_raw_frame(batch[i], msgs_[i].msg_len)`, incrementing `drop_count_` if the handler returns `false`.
    - Returns all `allocated` buffers to `pool_` via `pool_.release_batch(batch, allocated)` or `pool_.release(batch[i])`.
  - **Diagnostics:** `get_drops() const noexcept` returns `drop_count_`.

## 3. References

1. Stevens, W. Richard. "UNIX Network Programming, Volume 1: The Sockets Networking API", Addison-Wesley.
