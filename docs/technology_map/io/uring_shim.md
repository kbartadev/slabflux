# SlabFlux I/O: uring_shim ([`slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp))

## 1. Architectural Overview
Direct `liburing` usage across multiple I/O components scatters C-style initialization boilerplate, inconsistent error handling, and raw `::io_uring_*` ABI calls throughout the codebase, while standard wrapper abstractions often introduce heap allocations, virtual dispatch, or hidden locking that violate hot-path latency budgets. `slabflux::io::uring_shim` addresses this by providing a thin, zero-allocation, `inline` `noexcept` C++ wrapper over `<liburing.h>` for ring initialization, SQE acquisition, multishot receive, zero-copy send, and provided buffer ring management.

Composed of stateless free functions operating directly on caller-owned `io_uring`, `io_uring_sqe`, `io_uring_cqe`, and `io_uring_buf_ring` structures, the shim sits directly beneath SlabFlux's `io_uring` streams (`uring_ingress_stream`, `uring_egress_stream`, `uring_duplex_stream`), durable journals (`io_uring_durable_journal`, `mirrored_journal`), and egress engines (`baremetal_egress`), isolating higher-level I/O primitives from direct `::io_uring_*` calls.

## 2. Data Structures, Memory Layout & Alignment
This header defines no custom structs, classes, enums, or `static_assert`s. It operates directly on `liburing` ABI types:
- `io_uring`
- `io_uring_params`
- `io_uring_sqe`
- `io_uring_cqe`
- `io_uring_buf_ring`

## 3. Algorithms, Concurrency & Invariants
- **Ring Initialization & Error Handling:** `ring_init()` zero-initializes `io_uring_params`, sets `params.flags` and `params.sq_thread_idle`, and invokes `::io_uring_queue_init_params(entries, ring, &params)`. If the kernel returns `< 0`, it throws `std::runtime_error("io_uring_queue_init_params failed")`.
- **SQPOLL Submission:** `submit()` delegates to `::io_uring_submit(ring)`, avoiding syscalls when `IORING_SETUP_SQPOLL` is active and the kernel polling thread does not require a wakeup.
- **Provided Buffer Rings:** `buf_ring_add()` and `buf_ring_advance()` expose `liburing`'s lock-free provided buffer ring replenishment primitives for multishot receive paths.
- **Zero-Copy Send:** `prep_send_zc()` wraps `::io_uring_prep_send_zc` (requires Linux 6.0+).

## 4. Public API & Signatures
- `inline void ring_init(unsigned entries, io_uring* ring, uint32_t flags, uint32_t sq_idle)` (may throw `std::runtime_error`)
- `inline void ring_exit(io_uring* ring) noexcept`
- `inline void unregister_buffer_ring(io_uring* ring, int bgid) noexcept`
- `inline io_uring_sqe* get_sqe(io_uring* ring) noexcept`
- `inline void prep_recv_multishot(io_uring_sqe* sqe, int fd, void* buf, size_t len, int flags) noexcept`
- `inline int submit(io_uring* ring) noexcept`
- `inline unsigned peek_batch_cqe(io_uring* ring, io_uring_cqe** cqes, unsigned count) noexcept`
- `inline void prep_send_zc(io_uring_sqe* sqe, int fd, const void* buf, size_t len, int flags, unsigned zc_flags) noexcept`
- `inline void buf_ring_add(io_uring_buf_ring* br, void* addr, unsigned int len, uint16_t bid, int mask, int buf_offset) noexcept`
- `inline void buf_ring_advance(io_uring_buf_ring* br, int count) noexcept`
