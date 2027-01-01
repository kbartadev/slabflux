# SlabFlux I/O: io_uring Ingress (`io_uring_ingress.hpp`, [`uring_ingress_stream.hpp`](../../../include/slabflux/io/uring_ingress_stream.hpp))

## 1. Architectural Overview
Standard `epoll`-based socket loops require at least two syscalls per batch (`epoll_wait` followed by `recv`), incurring repeated user/kernel context switches and kernel-to-user `sk_buff` memory copies. While `AF_XDP` eliminates these overheads completely, it demands specialized NIC drivers and exclusive hardware queue ownership that are not always available in standard Linux deployments. `io_uring_ingress` bridges this gap as SlabFlux's high-throughput ingress adapter for generic POSIX sockets, leveraging `IORING_SETUP_SQPOLL` and pre-registered `spsc_pool` buffers (`IORING_REGISTER_BUFFERS`) to continuously harvest inbound payloads into user-space memory without hot-path syscalls or `copy_to_user` overhead, wrapping frames in `managed_data` or `wire_frame` and pushing them down an `spsc_conduit` to the downstream `branchless_engine`.

## 2. Zero-Syscall Network Polling
Standard `epoll` architectures require the application to call `epoll_wait()` to discover events, followed by `recv()` to extract the data—incurring two heavy kernel context switches per network tick.

The `io_uring_ingress` architecture neutralizes system calls entirely:
- **SQPOLL Thread**: The engine initializes the ring with the `IORING_SETUP_SQPOLL` flag. The Linux kernel dedicates an internal thread to actively poll the Submission Queue (SQ) residing in shared memory.
- **Continuous Submissions**: As soon as a packet is received, the application seamlessly links another `IORING_OP_RECV` request into the ring and advances the tail pointer. The kernel immediately processes it without the user-space thread ever executing a system call.

## 3. Fixed Buffers & Zero-Copy Alignment
To prevent the kernel from endlessly allocating and copying internal memory buffers (`sk_buff` payload replication):
- The module pre-allocates a massive array of aligned memory blocks from the `spsc_pool`.
- It registers these blocks permanently with the kernel using `IORING_REGISTER_BUFFERS`.
- When the NIC receives a packet, the kernel DMA engine deposits the payload directly into these pre-pinned user-space buffers, entirely avoiding the CPU-heavy `copy_to_user` trajectory.

## 4. Integration with SlabFlux Topology
Once the `io_uring_ingress` loop consumes a Completion Queue Entry (CQE) containing the network payload:
- It instantly wraps the buffer pointer in a `managed_data` or `wire_frame` structure.
- It pushes the pointer wait-free down a `spsc_conduit` directly to the `branchless_engine`, achieving end-to-end multi-threading without a single mutex.

## API & Symbols Reference
- `using EventType`
- `is_sqpoll_active()`
- `arm_socket()`
- `poll_hot_path()`

## Internal Dependencies
- [`slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
