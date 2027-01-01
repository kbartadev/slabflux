# SlabFlux Net: Network Conduit ([`slabflux/net/network_conduit.hpp`](../../../include/slabflux/net/network_conduit.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard cross-thread and socket queues rely on OS mutexes, condition variables, or unpadded shared atomic head/tail indices, causing thread yielding, kernel context-switch jitter, and severe L1 cache-coherency invalidations (false sharing) between producer and consumer cores.
- **What It Is For & Where It Fits:** Provides the lock-free, cache-line-fenced communication bus (`network_conduit`, aliased to `network_conduit_uring` on Linux `io_uring` builds or `network_conduit_socket` on socket builds) that decouples I/O threads from deterministic compute cores. Used as the transport primitive beneath `mesh_router`, `bimodal_shield_wiring`, `egress_shield_wiring`, and DAG execution edges. Use this component whenever state pointers or `wire_frame`s must cross thread or I/O boundaries without mutexes or allocator overhead.

## 1. Architectural Justification
The `network_conduit` is the physical communication bus that orchestrates the transfer of state pointers across multiple execution threads. It provides cross-core message passing strictly without operating system mutexes or thread-yielding.

## 2. Hardware Implementation Directives
- **Shadow-Cached Atomic Indices**: Standard atomic indices cause intense cache-coherency traffic (L1 invalidations) between cores. The conduit maintains isolated "shadow" indices for both the producer and consumer, synchronizing the global atomic only when bounds are exhausted.
- **Wait-Free Mechanics**: It operates as a bounded ring of pointers (`void*` or typed struct addresses). Writers push pointers wait-free; readers pop pointers wait-free.
- **Cache Line Fencing**: The producer state and consumer state are strictly separated by 64-byte padding boundaries, completely eradicating False Sharing at the silicon level.

## 3. Integration in the DAG
Conduits act as the explicit edges of the execution Directed Acyclic Graph (DAG). They isolate I/O threads from the computational core, ensuring that network jitter or OS interrupts never propagate latency spikes into the deterministic pricing algorithms.

## API & Symbols Reference
- `concept ConduitEvent`
- `struct wire_frame`
- `struct wire_protocol`
- `class network_conduit_socket`
- `class network_conduit_uring`
- `using os_socket_t`
- `deserialize()`
- `serialize()`
- `bind_socket()`
- `push_ref()`
- `poll_tx()`
- `poll_rx()`
- `is_alive()`
- `mark_dead()`
- `get_last_os_error()`
- `WSAGetLastError()`
- `network_conduit_uring()`
- `drain_tx_cqes()`
- `refill_rx()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
