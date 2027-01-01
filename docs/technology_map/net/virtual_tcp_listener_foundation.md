# Foundation: Virtual TCP Listener

**Header:** [`include/slabflux/net/virtual_tcp_listener.hpp`](../../../include/slabflux/net/virtual_tcp_listener.hpp)

## 1. Theoretical & Hardware Foundation
The POSIX `accept()` syscall couples passive connection establishment to kernel file-descriptor tables and SYN/accept backlog locks, introducing context switches and cross-core contention under high connection churn.

`virtual_tcp_listener` decouples handshake completion from application-level acceptance using a lock-free, bounded single-producer/single-consumer (SPSC) ring buffer:
- **Wait-Free Backlog Conduit:** Established connection identifiers (`uint32_t`) are pushed by the underlying transport/gateway when a SYN-ACK/ACK handshake reaches `ESTABLISHED`, and popped by the application thread in $O(1)$ without syscalls or blocking.
- **Cache-Line Isolation & Zero-Allocation Socket Mapping:** The listener is aligned to `core::CACHE_LINE_SIZE` (`alignas(core::CACHE_LINE_SIZE)`) to prevent false sharing. Rather than allocating new socket state on `accept()`, it indexes into a pre-allocated array of `tcp_transmission_control_block` structures (`&tcbs_[id & 1023]`) and returns a lightweight `virtual_tcp_socket` wrapper (or `virtual_tcp_socket(nullptr)` when empty).

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/net/virtual_tcp_listener.hpp`](../../../include/slabflux/net/virtual_tcp_listener.hpp)
- **Dependencies:** [`include/slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp), [`include/slabflux/net/virtual_tcp_socket.hpp`](../../../include/slabflux/net/virtual_tcp_socket.hpp).
- **Verified Symbols & Invariants:**
  - `slabflux::net::virtual_tcp_listener` — `alignas(core::CACHE_LINE_SIZE)` class holding `core::spsc_ring_conduit<uint32_t, 1024> backlog_queue_` and `tcp_transmission_control_block* tcbs_`.
  - `virtual_tcp_listener(tcp_transmission_control_block* tcbs) noexcept` — binds the listener to a pre-allocated TCB table.
  - `listen(uint16_t port) noexcept` — port registration entry point (currently returns `true` as a Nexus Routing Table integration point).
  - `accept() noexcept` — peeks `backlog_queue_.get_peek_slot(0)`; on hit, calls `backlog_queue_.consume_n(1)` and returns `virtual_tcp_socket(&tcbs_[id & 1023])`; on empty, returns `virtual_tcp_socket(nullptr)`.
  - `enqueue_established(uint32_t connection_id) noexcept` — reserves a slot via `backlog_queue_.get_reserved_slot(0)`, writes `connection_id`, and commits via `backlog_queue_.commit_n(1)`.

## 3. References
1. **Banga, G., & Druschel, P.** (1997). *Measuring the capacity of a Web server*. USENIX.
2. **Jeong, E., et al.** (2014). *mTCP: A highly scalable user-level TCP stack for multicore systems*. NSDI.
