# Blueprint: socket_duplex.hpp

**Header:** [`include/slabflux/io/socket_duplex.hpp`](../../../include/slabflux/io/socket_duplex.hpp)

## 1. Architectural Role
`socket_duplex` is a POSIX non-blocking bidirectional socket adapter in `namespace slabflux::io`. It batches both ingress (`::recvmmsg`) and egress (`::sendmmsg`) syscalls in a single `poll()` pass to connect standard OS sockets to SlabFlux pools, conduits, and `PipelineLogic` handlers when kernel-bypass transports are not used.

## 2. Core Components & API Quick-Reference

- **Class `alignas(64) socket_duplex<EventType, PipelineLogic, InboundPool, OutboundConduit, OutboundPool>`**:
  - **Constant**: `BATCH_SIZE = 32`.
  - **Constructor**:
    `socket_duplex(int fd, PipelineLogic& logic, InboundPool& in_pool, OutboundConduit& out_q, OutboundPool& out_pool)`
    Pre-initializes `rx_msgs_` / `rx_iovs_` and `tx_msgs_` / `tx_iovs_` (`BATCH_SIZE` entries each, 1 `iovec` per `mmsghdr`).
  - **`SLAB_HOT void poll() noexcept`**:
    1. **Ingress**: Allocates up to `BATCH_SIZE` `EventType*` buffers from `in_pool_` (via `make_batch` if available, else `make_raw()`), binds each `iovec` to `sizeof(EventType)`, calls `::recvmmsg(fd_, rx_msgs_, allocated, MSG_DONTWAIT, nullptr)`, invokes `logic_.on_raw_frame(rx_batch[i], rx_msgs_[i].msg_len)` for each received message (incrementing `ingress_drops_` on `false`), and releases all `allocated` buffers back to `in_pool_` (`release_batch` or `release`).
    2. **Egress**: Pops up to `BATCH_SIZE` `EventType*` pointers via `out_conduit_.pop_batch(tx_batch, BATCH_SIZE)`, binds each `iovec` to `sizeof(EventType)`, calls `::sendmmsg(fd_, tx_msgs_, tx_count, MSG_DONTWAIT)`, and releases all `tx_count` buffers back to `out_pool_` (`release_batch` or `release`).
  - **`[[nodiscard]] int get_fd() const noexcept`**: returns `fd_`.
  - **`[[nodiscard]] uint64_t get_ingress_drops() const noexcept`**: returns `ingress_drops_`.

## 3. Integration & Constraints
- **Non-Blocking Socket**: `fd_` is polled with `MSG_DONTWAIT`; callers should configure `fd_` as non-blocking. No `epoll` or `select` loop is embedded in `socket_duplex`.
- **Fixed Element Size**: Both `rx_iovs_` and `tx_iovs_` set `iov_len = sizeof(EventType)`.
- **Egress Partial-Send Behavior**: All `tx_count` popped items are released back to `out_pool_` after `::sendmmsg` regardless of its return value.
- **Header & Dependencies**: [`include/slabflux/io/socket_duplex.hpp`](../../../include/slabflux/io/socket_duplex.hpp), [`include/slabflux/io/socket_ingress.hpp`](../../../include/slabflux/io/socket_ingress.hpp), [`include/slabflux/io/socket_egress.hpp`](../../../include/slabflux/io/socket_egress.hpp).
