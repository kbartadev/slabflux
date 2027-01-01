# SlabFlux Net: Virtual TCP Acceptor ([`slabflux/net/virtual_tcp_acceptor.hpp`](../../../include/slabflux/net/virtual_tcp_acceptor.hpp))

## 1. Architectural Overview
Namespace: `slabflux::net`

Standard POSIX `accept()` requires a blocking or `epoll`-driven kernel syscall and allocates per-socket file descriptors, adding context-switch overhead and heap jitter when handing newly established connections to application handlers. `virtual_tcp_acceptor` bridges the OS-bypass TCP gateway and Layer 7 application handlers entirely in user-space. Its `poll_accept` loop drains established connection IDs from an SPSC `accept_queue_` (`spsc_ring_conduit<uint32_t, 1024>`) populated during L3/L4 handshake completion, skips `0xFFFFFFFF` TCB-exhaustion sentinels, resolves each `tcp_transmission_control_block` from `GatewayType`, wraps it in a stack-allocated, zero-allocation `virtual_tcp_socket`, and dispatches `handler.on_accept(new_sock, conn_id)`.

## 2. Data Structures, Memory Layout & Alignment
- `template <typename GatewayType> class alignas(64) virtual_tcp_acceptor`:
  - Cache-line-aligned (`alignas(64)`) to isolate acceptor state from adjacent hot-path structures.
  - `GatewayType& gateway_` — Reference to the underlying gateway providing `get_tcb(uint32_t conn_id)`.
  - `core::spsc_ring_conduit<uint32_t, 1024>* accept_queue_{nullptr}` — Non-owning pointer to the 1024-slot SPSC accept ring.

## 3. Algorithms, Concurrency & Invariants
- **Single-Consumer SPSC Polling**: `poll_accept()` returns immediately if `accept_queue_` is null. While `accept_queue_->available_to_peek() > 0`, it reads the head `uint32_t` connection ID via `get_peek_slot(0)`.
- **Aborted TCB Sentinel Handling**: If `conn_id == 0xFFFFFFFF`, the connection was aborted at L3 due to TCB exhaustion; the slot is consumed (`consume_n(1)`) and skipped without invoking the L7 handler.
- **Zero-Allocation Dispatch**: For valid `conn_id` values, `gateway_.get_tcb(conn_id)` is wrapped in a stack-allocated `virtual_tcp_socket`, passed to `handler.on_accept(new_sock, conn_id)`, and the ring slot is consumed.

## 4. Public API & Signatures
```cpp
namespace slabflux::net {
    template <typename GatewayType>
    class alignas(64) virtual_tcp_acceptor {
    public:
        explicit virtual_tcp_acceptor(
            GatewayType& gateway,
            core::spsc_ring_conduit<uint32_t, 1024>* accept_q
        ) noexcept;

        template <typename Handler>
        SLAB_HOT void poll_accept(Handler& handler) noexcept;
    };
}
```
- `virtual_tcp_acceptor`: Binds the acceptor to `gateway` and the SPSC `accept_q`.
- `poll_accept`: Drains all ready connection IDs from `accept_queue_` and invokes `handler.on_accept(virtual_tcp_socket, uint32_t)` for each valid connection.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp)
- [`slabflux/net/virtual_tcp_socket.hpp`](../../../include/slabflux/net/virtual_tcp_socket.hpp)
- [`slabflux/net/tcp_transmission_control_block.hpp`](../../../include/slabflux/net/tcp_transmission_control_block.hpp)
