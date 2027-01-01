# Blueprint: socket_egress.hpp

**Header:** [`include/slabflux/io/socket_egress.hpp`](../../../include/slabflux/io/socket_egress.hpp)

## 1. Architectural Role
`socket_egress` is a unidirectional POSIX socket egress adapter in `namespace slabflux::io`. It drains outbound `EventType*` bursts from a SlabFlux conduit and submits them over a standard POSIX socket using a single non-blocking `::sendmmsg` syscall per burst.

## 2. Core Components & API Quick-Reference

- **Class `alignas(64) socket_egress<EventType, ConduitType, PoolType>`**:
  - **Constructor**:
    `socket_egress(int fd, ConduitType& conduit, PoolType& pool)`
    Stores `fd_`, `tx_conduit_`, and `pool_`, and pre-initializes member `msgs_[32]` / `iovs_[32]`.
  - **`SLAB_HOT void poll() noexcept`**:
    1. Pops up to `32` `EventType*` pointers via `tx_conduit_.pop_batch(batch, 32)`.
    2. Populates stack-local `struct mmsghdr msgs[32]` and `struct iovec iovs[32]` with `iov_base = batch[i]` and `iov_len = sizeof(EventType)`.
    3. Calls `::sendmmsg(fd_, msgs, count, MSG_DONTWAIT)`.
    4. Releases buffers back to `pool_` via `pool_.release(batch[i])`: if `sent >= 0` and `sent < count`, releases `[sent, count)` as well as `[0, sent)`.

## 3. Integration & Constraints
- **Fixed Transmit Size**: Each `iovec` transmits `sizeof(EventType)` bytes.
- **Error Return Edge Case**: If `::sendmmsg` returns `< 0` (e.g., `-1` on `EAGAIN`/`EWOULDBLOCK`), neither the `sent >= 0` partial-send loop nor the `sent > 0` reclamation loop releases `batch[0..count-1]` back to `pool_`.
- **Pool & Conduit Contracts**: `ConduitType` must provide `pop_batch(EventType**, size_t)` and `PoolType` must provide `release(EventType*)`.
- **Header & Dependencies**: [`include/slabflux/io/socket_egress.hpp`](../../../include/slabflux/io/socket_egress.hpp), [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`include/slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp).
