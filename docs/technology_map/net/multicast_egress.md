# SlabFlux Net: Multicast Egress ([`slabflux/net/multicast_egress.hpp`](../../../include/slabflux/net/multicast_egress.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard synchronous `sendto()` syscalls block the calling thread during kernel socket buffer copies and incur per-packet routing-table lookups and syscall transition overhead, injecting tail-latency jitter into deterministic sequencer broadcast loops.
- **What It Is For & Where It Fits:** Provides zero-copy asynchronous UDP multicast transmission (`multicast_egress`) over `io_uring` (`io_uring_prep_sendto`), supporting both IPv4 and IPv6 multicast groups with `SO_DONTROUTE` enabled to bypass kernel routing lookups. Used by the Master Sequencer to broadcast `wire_frame_lsn<Payload>` frames directly from Slab memory to subscriber nodes. Use this component when a single producer must broadcast LSN-sequenced frames over UDP multicast without blocking or copying payload buffers.

## 1. Architectural Overview
**Namespace:** `slabflux::net`

`multicast_egress` provides zero-copy UDP multicast egress for the Master Sequencer, broadcasting `wire_frame_lsn<Payload>` frames to the Board via `io_uring`. It supports both IPv4 and IPv6 multicast group addresses and bypasses synchronous kernel `sendto()` calls and kernel routing table lookups on the hot path.

- **Execution Model:** Non-blocking, asynchronous submission through a caller-owned `struct io_uring&`.
- **Memory Model:** Zero-copy on transmission; `io_uring_prep_sendto` points directly to the caller-supplied `const wire_frame_lsn<Payload>*` in Slab memory, which must remain valid until the kernel completes the SQE.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename Payload> class multicast_egress`
| Member | Type | Description |
|---|---|---|
| `ring_` | `struct io_uring&` | Reference to the `io_uring` instance used for SQE submission. |
| `socket_fd_` | `int` | UDP datagram socket descriptor (`AF_INET` or `AF_INET6`, `SOCK_DGRAM`). |
| `group_addr_` | `union { struct sockaddr_in v4; struct sockaddr_in6 v6; }` | Pre-populated destination multicast socket address. |
| `is_ipv6_` | `bool` | Address-family selector determined at construction time. |

No custom `alignas` or `static_assert` constraints are declared on `multicast_egress`.

## 3. Algorithms, Concurrency & Invariants

1. **Dynamic Address-Family Selection (Constructor):**
   - Inspects `multicast_ip` using `__builtin_strchr(multicast_ip, ':') != nullptr`.
   - **IPv6 Path:** Creates an `AF_INET6`, `SOCK_DGRAM` socket, configures `group_addr_.v6` with `inet_pton` and `htons(port)`, and sets `IPV6_MULTICAST_HOPS` to `1`.
   - **IPv4 Path:** Creates an `AF_INET`, `SOCK_DGRAM` socket, configures `group_addr_.v4` with `inet_pton` and `htons(port)`, and sets `IP_MULTICAST_TTL` to `1`.
   - **Kernel Routing Bypass:** Sets `SO_DONTROUTE = 1` on `socket_fd_` via `setsockopt(SOL_SOCKET, SO_DONTROUTE, ...)` to skip kernel routing logic.

2. **Asynchronous Multicast Broadcast (`broadcast`):**
   - Acquires an SQE via `io_uring_get_sqe(&ring_)`.
   - Prepares `io_uring_prep_sendto` (explicitly chosen over `io_uring_prep_send` so destination address and buffer pointer remain separate) with `MSG_DONTWAIT`, `sizeof(*frame)`, and the appropriate `sockaddr_in` / `sockaddr_in6` union member based on `is_ipv6_`.
   - Submits immediately via `io_uring_submit(&ring_)`.

## 4. Public API & Signatures
```cpp
template<typename Payload>
class multicast_egress {
public:
    multicast_egress(struct io_uring& ring, const char* multicast_ip, int port);

    inline void broadcast(const wire_frame_lsn<Payload>* frame) noexcept;
};
```
- **`multicast_egress(ring, multicast_ip, port)`**: Opens the UDP socket, parses the IPv4 or IPv6 multicast address, sets multicast hop/TTL limit to `1`, and enables `SO_DONTROUTE`.
- **`broadcast(frame)`**: Enqueues and submits an asynchronous `sendto` SQE for `frame` (`sizeof(*frame)` bytes) to the configured multicast group. Marked `noexcept`.

## 5. Internal Dependencies
- No `#include "slabflux/..."` directives (includes `"wire_frame_lsn.hpp"` via relative header inclusion).
