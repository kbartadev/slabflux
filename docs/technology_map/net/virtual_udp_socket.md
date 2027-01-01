# SlabFlux Net: Virtual UDP Socket ([`slabflux/net/virtual_udp_socket.hpp`](../../../include/slabflux/net/virtual_udp_socket.hpp))

## 1. Architectural Overview
Namespace: `slabflux::net`

Standard UDP socket wrappers either incur POSIX `sendto()` syscalls or rely on virtual-function interfaces to abstract over different network backends, introducing indirect-branch mispredictions and intermediate buffering overhead. `virtual_udp_socket<GatewayType>` provides a zero-allocation, compile-time polymorphic OS-bypass UDP socket handle bound to a local port and a gateway reference. Using SFINAE-constrained perfect forwarding (`send_to`, `send_to_ipv6`), it dispatches datagrams directly to the underlying gateway (`send_udp`, `send_udp_ipv6`) without virtual dispatch or extra copies, decoupling application datagram emission from whether the underlying gateway topology uses ARP resolution or a stateless internal mesh.

## 2. Data Structures, Memory Layout & Alignment
- `template <typename GatewayType> class virtual_udp_socket`:
  - `GatewayType& gateway_` — Reference to the underlying IPv4/IPv6 UDP gateway.
  - `uint16_t local_port_` — Bound local UDP port number.

## 3. Algorithms, Concurrency & Invariants
- **SFINAE Perfect Forwarding**: `send_to()` and `send_to_ipv6()` use trailing return types (`decltype(std::declval<GatewayType>().send_udp(...))` and `send_udp_ipv6(...)`) to forward arguments directly to the gateway's native signature without virtual dispatch or intermediate buffering.
- If `GatewayType` does not implement `send_udp` or `send_udp_ipv6` for the supplied arguments, the corresponding overload is cleanly removed via SFINAE at compile time.

## 4. Public API & Signatures
```cpp
namespace slabflux::net {
    template <typename GatewayType>
    class virtual_udp_socket {
    public:
        explicit virtual_udp_socket(GatewayType& gateway, uint16_t local_port) noexcept;
        [[nodiscard]] SLAB_FORCE_INLINE uint16_t get_local_port() const noexcept;

        template <typename... Args>
        SLAB_HOT auto send_to(Args&&... args) noexcept
            -> decltype(std::declval<GatewayType>().send_udp(std::forward<Args>(args)...));

        template <typename... Args>
        SLAB_HOT auto send_to_ipv6(Args&&... args) noexcept
            -> decltype(std::declval<GatewayType>().send_udp_ipv6(std::forward<Args>(args)...));
    };
}
```
- `virtual_udp_socket`: Binds the socket handle to `gateway` and `local_port`.
- `get_local_port`: Returns `local_port_`.
- `send_to`: Forwards arguments to `gateway_.send_udp(...)`.
- `send_to_ipv6`: Forwards arguments to `gateway_.send_udp_ipv6(...)`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
