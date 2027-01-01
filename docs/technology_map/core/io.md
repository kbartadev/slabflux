# SlabFlux Core: `io_uring` I/O Subsystem

## 1. Architectural Overview
Traditional POSIX socket loops (`epoll`/`recv`/`send`) incur per-packet syscall transitions, kernel-to-userspace buffer copies, and user-managed buffer allocation overhead on every I/O event, saturating CPU cycles before application logic runs.

To eliminate this bottleneck on Linux, the `slabflux::io` (and `slabflux::io::uring_shim`) subsystem provides an asynchronous `io_uring` transport layer (`uring_ingress`, `uring_egress`, `uring_duplex`, and `uring_shim`). It configures `IORING_SETUP_SQPOLL` rings, kernel-managed provided buffer rings (`BGID_INGRESS`), multishot receives (`prep_recv_multishot`), and zero-copy sends (`prep_send_zc`) to move `transport::raw_tcp_frame` payloads between network sockets and `TargetConduit` / `PoolType` memory pools with minimal syscall overhead. Use these endpoints when building high-throughput ingress, egress, or duplex network pipelines on Linux. There is no single `io.hpp` in `include/slabflux/`; instead, the `io_uring` I/O primitives are organized under `include/slabflux/io/`, notably [`uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp), [`uring_ingress.hpp`](../../../include/slabflux/io/uring_ingress.hpp), [`uring_egress.hpp`](../../../include/slabflux/io/uring_egress.hpp), and [`uring_duplex.hpp`](../../../include/slabflux/io/uring_duplex.hpp).

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename TargetConduit, std::size_t TotalEntries = 512> class alignas(64) uring_ingress`** ([`uring_ingress.hpp`](../../../include/slabflux/io/uring_ingress.hpp)):
  - Enforces power-of-2 `TotalEntries` via `static_assert`.
  - `static constexpr std::size_t BUFFER_STRIDE = 2048`, `static constexpr uint16_t BGID_INGRESS = 1`, `static constexpr std::size_t MAX_BURST_SIZE = 32`.
  - Holds `io_uring ring_{}`, `io_uring_buf_ring* ibr_{nullptr}` (page-aligned via `posix_memalign`), `char* cached_pool_base_{nullptr}` (`mmap` pool of `TotalEntries * BUFFER_STRIDE` bytes), `TargetConduit& conduit_`, `std::atomic<bool>& running_sentinel_`, and `alignas(64) uint64_t total_ingressed_{0}`.
- **`template <typename TargetConduit, typename PoolType, std::size_t TotalEntries = 512> class alignas(64) uring_egress`** ([`uring_egress.hpp`](../../../include/slabflux/io/uring_egress.hpp)):
  - Enforces power-of-2 `TotalEntries` via `static_assert`.
  - Holds `io_uring ring_{}`, `TargetConduit& interconnect_conduit_`, `PoolType& mem_pool_`, `std::atomic<bool>& running_sentinel_`, `alignas(64) std::size_t inflight_count_{0}`, and `char* cached_pool_base_{nullptr}`.

## 3. Algorithms, Concurrency & Invariants
- **Ring Initialization & SQPOLL Fallback:**
  - Both `uring_ingress` and `uring_egress` attempt `::io_uring_queue_init_params` with `IORING_SETUP_SQPOLL | IORING_SETUP_COOP_TASKRUN | IORING_SETUP_SINGLE_ISSUER` and `sq_thread_idle = 2000`.
  - If unsupported, `uring_egress` falls back to `IORING_SETUP_SQPOLL`, and then to standard `::io_uring_queue_init(TotalEntries, &ring_, 0)` (throwing `std::runtime_error` on failure).
  - Under `SQPOLL`, submission avoids syscalls unless `IORING_SQ_NEED_WAKEUP` is observed on `ring.sq.kflags` via `::io_uring_smp_load_acquire`.
- **Provided Buffer Ring & Multishot Receive (`uring_ingress`):**
  - Registers a provided buffer ring (`BGID_INGRESS = 1`) via `::io_uring_register_buf_ring`, populating each slot at `base + offsetof(transport::raw_tcp_frame, data)`.
  - Primes a multishot receive (`uring_shim::prep_recv_multishot`) with `IOSQE_BUFFER_SELECT` and `buf_group = BGID_INGRESS`.
- **`uring_shim` Thin Wrappers** ([`uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)):
  - Wraps `liburing` calls: `ring_init`, `ring_exit`, `unregister_buffer_ring`, `get_sqe`, `prep_recv_multishot`, `submit`, `peek_batch_cqe`, `prep_send_zc`, `buf_ring_add`, and `buf_ring_advance`.

## 4. Public API & Usage
- **`slabflux::io::uring_shim`** ([`uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)):
  - `ring_init(unsigned entries, io_uring* ring, uint32_t flags, uint32_t sq_idle)` / `ring_exit(io_uring* ring) noexcept`
  - `get_sqe(io_uring* ring) noexcept` / `submit(io_uring* ring) noexcept` / `peek_batch_cqe(...) noexcept`
  - `prep_recv_multishot(...) noexcept` / `prep_send_zc(...) noexcept`
  - `buf_ring_add(...) noexcept` / `buf_ring_advance(...) noexcept` / `unregister_buffer_ring(...) noexcept`
- **`uring_ingress` / `uring_egress`:** Non-copyable ring endpoints configured with `is_sqpoll_active() const noexcept`.

## 5. Linked Headers & Related Docs
- [`include/slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
- [`include/slabflux/io/uring_ingress.hpp`](../../../include/slabflux/io/uring_ingress.hpp)
- [`include/slabflux/io/uring_egress.hpp`](../../../include/slabflux/io/uring_egress.hpp)
- [`include/slabflux/io/uring_duplex.hpp`](../../../include/slabflux/io/uring_duplex.hpp)
- [`include/slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
