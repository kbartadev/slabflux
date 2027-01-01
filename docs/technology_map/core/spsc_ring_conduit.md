# SlabFlux Core: SPSC Ring Conduit ([`spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp))

## 1. Architectural Overview
Even lock-free pointer-passing queues require either a separate pool allocation or an intermediate stack or heap copy when producers construct structured payloads before enqueuing them, adding memory-bandwidth overhead and cache pollution on the hot path.

`slabflux::core::spsc_ring_conduit` evolves the standard SPSC conduit into a zero-copy, two-phase (`reserve` / `commit`) Single-Producer Single-Consumer ring buffer that exposes distinct allocation and commitment phases, allowing producers to construct value-type objects directly inside the ring's backing storage before publishing them to the consumer. It powers SlabFlux's virtual TCP stack (`virtual_tcp_socket.hpp`, `tcp_flow_engine.hpp`, `tcp_temporal_wheel.hpp`, `public_tcp_gateway.hpp`, `virtual_tcp_listener.hpp`, `virtual_tcp_acceptor.hpp`, `network_conduit_virtual.hpp`), shared-memory ingress/egress (`shm_ingress.hpp`, `shm_egress.hpp`), and security validation (`x509_validator.hpp`) wherever a 1:1 producer-consumer boundary passes value types directly without intermediate copies.

## 2. Two-Phase Commit
- **Reserve Phase**: Producers invoke `.reserve()` to claim a memory slot exclusively and construct the object directly within the ring buffer's memory span.
- **Commit Phase**: Producers invoke `.commit()` to publish the memory barrier to the consumer.

This eliminates intermediary stack object copies entirely, pushing data straight from the network parsing logic to the destination thread natively.

## API & Symbols Reference
- `using ValueType`
- `attach_fault_reporter()`
- `on_conduit_full_drop()`
- `on_raw_frame()`
- `try_push()`
- `pop()`
- `is_data_available()`
- `available_to_peek()`
- `get_peek_slot()`
- `peek_at()`
- `peek()`
- `try_pop()`
- `constexpr()`
- `get_ingress_cursor()`
- `get_egress_cursor()`
- `reserve_batch_space()`
- `get_reserved_slot()`
- `reserve_at()`
- `commit_push()`
- `commit_n()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
