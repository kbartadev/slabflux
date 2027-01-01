# Foundation: socket_egress.hpp

**Header:** [`include/slabflux/io/socket_egress.hpp`](../../../include/slabflux/io/socket_egress.hpp)

## 1. Theoretical & Hardware Foundation

- **Syscall Amortization with `sendmmsg`:** `socket_egress` bridges lock-free in-memory conduits to a POSIX socket file descriptor. Instead of issuing one `send()` syscall per event, it drains up to 32 events from `tx_conduit_` and submits them in a single `::sendmmsg(fd_, msgs, count, MSG_DONTWAIT)` kernel transition, amortizing syscall and socket-lock overhead across the burst.
- **Non-Blocking Partial-Send Reclamation:** Under `MSG_DONTWAIT`, kernel socket send buffers can saturate and cause `::sendmmsg` to return `sent < count` (or `-1` on `EAGAIN`/`EWOULDBLOCK`). Buffers for both transmitted items (`[0, sent)`) and unsent items when `sent >= 0 && sent < count` (`[sent, count)`) are returned to `pool_` via `pool_.release(batch[i])` to prevent pool leaks.

## 2. Grounding in Codebase

- **Verified Header:** [`include/slabflux/io/socket_egress.hpp`](../../../include/slabflux/io/socket_egress.hpp) (namespace `slabflux::io`)
- **Verified Symbols & Invariants:**
  - `template <typename EventType, typename ConduitType, typename PoolType> class alignas(64) socket_egress`:
    - Constructor initializes `fd_`, `tx_conduit_`, `pool_`, and pre-links member `msgs_[32]` / `iovs_[32]` arrays.
    - `poll()` (`SLAB_HOT`):
      - Pops up to 32 `EventType*` items via `tx_conduit_.pop_batch(batch, 32)`.
      - Populates local `struct mmsghdr msgs[32]` and `struct iovec iovs[32]` (`iov_len = sizeof(EventType)`).
      - Calls `::sendmmsg(fd_, msgs, count, MSG_DONTWAIT)`.
      - Releases `[sent, count)` if `sent < count && sent >= 0`, and releases `[0, sent > 0 ? sent : 0)` back to `pool_`.

## 3. References

1. **Stevens, W. Richard.** *UNIX Network Programming, Volume 1*. Addison-Wesley.
