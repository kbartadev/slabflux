# SlabFlux I/O: socket_egress ([`slabflux/io/socket_egress.hpp`](../../../include/slabflux/io/socket_egress.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Transmitting outbound frames one packet at a time via `send()`/`write()` multiplies kernel transitions, while failing to reclaim unsent buffers after partial sends leaks slab pool capacity.
- **What It Is For & Where It Fits:** `slabflux::io::socket_egress` is the legacy POSIX syscall-based egress adapter that drains up to 32 outbound `EventType*` pointers per `poll()` from `tx_conduit_`, transmits them over `fd_` in a single non-blocking `::sendmmsg(..., MSG_DONTWAIT)` call, and returns both sent and unsent tail buffers to `pool_`. Use it when bridging outbound SlabFlux conduits onto a standard POSIX socket without kernel bypass.

## 1. Architectural Overview
- **Namespace**: `slabflux::io`
- **Role in SlabFlux**: `socket_egress` is the legacy POSIX syscall-based egress adapter that drains outbound `EventType*` pointers from `tx_conduit_` and transmits them over a socket file descriptor `fd_` using `::sendmmsg`.
- **Execution & Memory Model**: Amortizes kernel transitions by batching up to 32 `EventType` buffers into a single `::sendmmsg(..., MSG_DONTWAIT)` syscall. Returns transmitted (and any unsent) buffers to `pool_` immediately after the syscall without dynamic allocation.
- **Concurrency Model**: Single-consumer polling from `tx_conduit_` (`pop_batch`) paired with lock-free/slab buffer reclamation to `pool_`.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename EventType, typename ConduitType, typename PoolType> class alignas(64) socket_egress`
- `int fd_`: Target POSIX socket file descriptor.
- `ConduitType& tx_conduit_`: Outbound conduit drained via `pop_batch(batch, 32)`.
- `PoolType& pool_`: Slab/memory pool to which `EventType*` buffers are returned via `pool_.release(...)`.
- `struct mmsghdr msgs_[32]`, `struct iovec iovs_[32]`: Member scatter/gather arrays initialized in the constructor (note: `poll()` currently allocates local `struct mmsghdr msgs[32]` and `struct iovec iovs[32]` on the stack).

## 3. Algorithms, Concurrency & Invariants
1. **Burst Drain**: `poll()` pops up to 32 pointers into `EventType* batch[32]` via `tx_conduit_.pop_batch(batch, 32)`.
2. **Vectorized Syscall**: If `count > 0`, zeroes a local `mmsghdr msgs[32]` array, binds `iovs[i].iov_base = batch[i]` and `iovs[i].iov_len = sizeof(EventType)` with `msg_iovlen = 1`, and invokes `::sendmmsg(fd_, msgs, count, MSG_DONTWAIT)`.
3. **Partial Send & Reclamation**:
   - If `sent >= 0 && sent < count` (`SL_EXPECT_FALSE`), releases the unsent tail `[sent, count)` via `pool_.release(batch[i])` to prevent pool leaks.
   - Releases the transmitted prefix `[0, sent > 0 ? sent : 0)` via `pool_.release(batch[i])`. (Note: if `sent < 0`, e.g., `EAGAIN` / `EWOULDBLOCK`, neither loop releases `batch[0 .. count-1]`.)

## 4. Public API & Signatures
- **Constructor**:
  ```cpp
  socket_egress(int fd, ConduitType& conduit, PoolType& pool)
  ```
- **Hot-Path Poller**:
  ```cpp
  SLAB_HOT void poll() noexcept
  ```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
