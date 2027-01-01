# Foundation: matrix_nexus.hpp

**Header:** [`include/slabflux/hft/matrix_nexus.hpp`](../../../include/slabflux/hft/matrix_nexus.hpp)

## Background & Purpose
- **Why It Exists:** Traditional POSIX socket loops (`recv`/`epoll`) incur per-packet syscall overhead, kernel-to-user-space buffer copies, and wake-up latency, while per-connection dynamic buffers fragment memory and stall L1 caches under bursty network traffic.
- **What It Is For & Where It Fits:** `matrix_nexus` is the kernel-bypassing `io_uring` network ingress engine in `slabflux::hft`. It pairs an `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` ring with a kernel-shared `io_uring_buf_ring` backed by `slabflux::core::pool<char, Capacity>` and a multishot receive SQE (`io_uring_prep_recv_multishot`), feeding received `inbound_frame` slices zero-copy into `slabflux::transport::tcp_stream_defragmenter` and `baremetal_parser` before invoking `BusinessLogic`. Use it as the top-level ingress poll loop (`poll_and_execute`) for HFT or low-latency TCP/HTTP services running on Linux `io_uring`.

## 1. Architectural Overview
Namespace: `slabflux::hft`

`matrix_nexus` is the kernel-bypassing `io_uring` network ingress engine for HFT workloads. It pairs an SQPOLL-enabled `io_uring` instance with a kernel-registered `io_uring_buf_ring` backed by a `slabflux::core::pool<char, Capacity>` and a multishot receive SQE (`io_uring_prep_recv_multishot`). Received chunks are fed zero-copy into a `tcp_stream_defragmenter` and `baremetal_parser` pipeline to reassemble `http_frame` sessions and invoke `BusinessLogic`.

## 2. Data Structures, Memory Layout & Alignment
- **`template<typename BusinessLogic, size_t Capacity = 1024> struct alignas(slabflux::core::CACHE_LINE_SIZE) matrix_nexus`**
  - Alignment: `alignas(slabflux::core::CACHE_LINE_SIZE)` (64-byte cache-line boundary).
  - Constants:
    - `static constexpr uint16_t BUFFER_GROUP_ID = 1`
    - `static constexpr unsigned BATCH_LIMIT = 8`
  - Nested struct:
    - `struct inbound_frame`
      - `const char* data` — Pointer to the raw buffer slot in `memory_pool`.
      - `std::size_t payload_length` — Received byte count (`cqe->res`).
      - `std::size_t connection_id` — Connection identifier (`cqe->user_data`).
  - Fields:
    - `io_uring ring` — Kernel `io_uring` submission/completion ring.
    - `io_uring_buf_ring* buf_ring` — Kernel-shared provided buffer ring.
    - `slabflux::core::pool<char, Capacity>& memory_pool` — External buffer pool backing the 4096-byte ring slots.
    - `BusinessLogic& logic` — Reference to downstream application handler.
    - `slabflux::transport::session_storage_registry<slabflux::transport::http_frame, 1024> registry` — Per-connection frame state registry.
    - `slabflux::transport::tcp_stream_defragmenter<slabflux::transport::baremetal_parser, slabflux::transport::http_frame, BusinessLogic, inbound_frame> defragmenter` — TCP stream defragmentation and HTTP frame parser.
    - `unsigned buf_ring_tail = 0` — Local follower index for buffer ring replenishment.

## 3. Algorithms, Concurrency & Invariants
- **Initialization (`matrix_nexus` constructor):**
  - Configures `io_uring_params` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` pinned to `sq_thread_cpu = 3` and initializes a 4096-entry ring (`io_uring_queue_init_params`).
  - Registers `buf_ring` via `io_uring_setup_buf_ring` for `BUFFER_GROUP_ID = 1` and populates all `memory_pool.capacity()` 4096-byte buffers (`io_uring_buf_ring_add` + `io_uring_buf_ring_advance`).
  - Arms a single multishot receive (`io_uring_prep_recv_multishot` on fixed fd `0`) with `IOSQE_BUFFER_SELECT | IOSQE_FIXED_FILE` and `sqe->buf_group = BUFFER_GROUP_ID`, then submits via `io_uring_submit(&ring)`.
- **Hot-Path Poll & Replenish (`poll_and_execute`):**
  - Loads `ring.cq.ktail` with `io_uring_smp_load_acquire` and compares against `*ring.cq.khead`; returns immediately if empty (`[[likely]]`).
  - Caps batch processing at `BATCH_LIMIT` (`8`) CQEs using `#pragma GCC unroll 8`.
  - For each CQE: extracts buffer ID `bid = cqe->flags >> IORING_CQE_BUFFER_SHIFT`, resolves `ptr = memory_pool.get_raw_ptr_by_id(bid)`, prefetches into L1 (`__builtin_prefetch(ptr, 0, 3)`), and if `cqe->res > 0` (`SL_EXPECT_TRUE`), constructs `inbound_frame` and dispatches `defragmenter.on(frame)`.
  - Immediately returns the 4096-byte buffer `bid` to `buf_ring` via `io_uring_buf_ring_add`.
  - Publishes CQE consumption via `io_uring_smp_store_release(ring.cq.khead, head + batch_count)` and advances the buffer ring tail via `io_uring_buf_ring_advance`.

## 4. Public API & Signatures
- `template<typename BusinessLogic, size_t Capacity = 1024> struct alignas(slabflux::core::CACHE_LINE_SIZE) matrix_nexus`
  - `struct inbound_frame`
  - `matrix_nexus(slabflux::core::pool<char, Capacity>& p, BusinessLogic& bl)`
  - `[[gnu::always_inline]] inline void poll_and_execute() noexcept`

## 5. Internal Dependencies
- [`slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
- [`slabflux/transport/http_frame.hpp`](../../../include/slabflux/transport/http_frame.hpp)
- [`slabflux/transport/baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp)
- [`slabflux/transport/tcp_stream_defragmenter.hpp`](../../../include/slabflux/transport/tcp_stream_defragmenter.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)

## Bibliography
1. Axboe, Jens. "Efficient IO with io_uring", Oracle, 2019.
2. Intel Corporation. "Intel® Intrinsics Guide" (AVX2 `_mm256_movemask_epi8`, `_mm256_cmpeq_epi8`).
