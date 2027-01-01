# SlabFlux Core: Fused Nexus Node ([`fused_nexus_node.hpp`](../../../include/slabflux/core/fused_nexus_node.hpp))

## 1. Architectural Overview
Traditional `epoll()` and `recv()` network loops incur repeated user-kernel context switches, system-call overhead, and kernel-to-user socket buffer copies, preventing deterministic microsecond-scale ingestion under high packet rates. `slabflux::core::fused_nexus_node` serves as SlabFlux's kernel-bypass network ingress gateway between the Linux kernel's network stack and deterministic Shared Memory (SHM) frame buffers. Instantiated by the runtime (`rte::environment`), it composes `net::server_ingress` (`io_uring` with `SQPOLL`), `pinned_allocator_spsc`, and `io_uring_buf_ring` multishot receive (`IORING_OP_RECV_MULTISHOT`) to eradicate context-switch overhead, land arriving network packets directly into pre-allocated `wire_frame` buffers, and dispatch them into downstream `PipelineLogic` (such as `spsc_ring_conduit` or `spsc_conduit`).

## 2. Zero-Syscall Polling
Traditional network I/O requires continuous `epoll()` or `recv()` system calls, destroying deterministic cycle budgets.
- The Nexus configures `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF`.
- The Linux kernel spins a dedicated kernel thread pinned to an isolated CPU core.
- This kernel thread continuously polls the Submission Queue (SQ) ring buffer entirely via shared memory, completely removing user-kernel boundary transitions for the application.

## 3. Multishot Buffer Rings (`io_uring_buf_ring`)
- The Nexus maps the DMA memory pool (such as `pinned_allocator_spsc`) directly into the `io_uring` kernel space.
- Arriving network packets are written directly into pre-allocated C++ `wire_frame` structs by the NIC/kernel without any intermediate user-space copying.
- Multishot receive requests (`IORING_OP_RECV_MULTISHOT`) allow a single SQE to generate multiple Completion Queue Events (CQEs) as data streams in, achieving millions of messages per second with minimal SQ replenishment.

## 4. Cooperative Task Routing
- Utilizes `IORING_SETUP_SINGLE_ISSUER | IORING_SETUP_COOP_TASKRUN` to optimize CPU scheduling.
- Prevents the kernel from unnecessarily interrupting the hot-path application thread with inter-processor interrupts (IPIs) or POSIX signals.

## API & Symbols Reference
- `get_full_drop_count()`
- `get_ring()`
- `get_ring_fd()`
- `replenish_rx_buffers()`
- `arm_multishot_recv()`

## Internal Dependencies
- [`slabflux/core/pinned_allocator_spsc.hpp`](../../../include/slabflux/core/pinned_allocator_spsc.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/net/server_ingress.hpp`](../../../include/slabflux/net/server_ingress.hpp)
