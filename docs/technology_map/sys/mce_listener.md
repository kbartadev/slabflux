# SlabFlux Sys: MCE Listener ([`mce_listener.hpp`](../../../include/slabflux/sys/mce_listener.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Issuing synchronous or non-blocking `read()` syscalls against `/dev/mcelog` inside a hot polling loop incurs kernel-user context switches and syscall jitter, while ignoring hardware faults risks continuing execution on corrupted memory or CPU state.
- **What It Is For & Where It Fits:** Polls `/dev/mcelog` asynchronously via `io_uring` (`io_uring_peek_cqe` in user space) into a cache-aligned 40-byte frame buffer to detect uncorrected Machine Check Exceptions (`VAL` and `UC` status bits). It is instantiated by [`server_ingress.hpp`](../../../include/slabflux/net/server_ingress.hpp) (`hardware_monitor_`) for zero-syscall health checks on the ingress thread. Engineers should use it in deterministic polling loops that must abort on uncorrected hardware faults without syscall overhead.

## 1. Architectural Overview
The `mce_listener` class in namespace `slabflux::sys` is a hardware exception monitor that interfaces with Linux `/dev/mcelog` to detect uncorrected Machine Check Exceptions (MCEs) without introducing blocking system calls on the hot path.

Instead of issuing synchronous or non-blocking `read()` syscalls during polling, `mce_listener` uses an asynchronous `io_uring` ring buffer to submit reads in the background and inspect completion queue entries (CQEs) purely from user-space memory.

## 2. Data Structures, Memory Layout & Alignment
`mce_listener` owns the file descriptor, `io_uring` instance, and a cache-line-aligned MCE frame buffer:

- `int fd_{-1}`: File descriptor for `/dev/mcelog` opened with `O_RDONLY | O_NONBLOCK | O_CLOEXEC`.
- `uint64_t last_check_tsc_{0}`: Reserved timestamp counter field.
- `static constexpr uint64_t MCE_POLL_INTERVAL_CYCLES = 3'000'000ULL`: Polling interval constant (~1 ms at 3 GHz).
- `struct io_uring ring_`: `liburing` submission/completion ring initialized with queue depth `2` and flags `0`.
- `alignas(64) uint8_t opaque_frame_[40]`: 40-byte MCE record buffer aligned to a 64-byte cache line to avoid false sharing and split-line DMA/kernel copies.
- `bool read_inflight_{false}`: In-flight state flag.

## 3. Algorithms, Concurrency & Invariants
1. **Initialization & Teardown:**
   - The constructor opens `/dev/mcelog`. If successful (`fd_ != -1`), it calls `io_uring_queue_init(2, &ring_, 0)` and primes the ring by calling `submit_read()`.
   - The destructor tears down the ring via `io_uring_queue_exit(&ring_)` and closes `fd_` if `fd_ != -1`.
2. **Zero-Syscall Health Polling (`check_health()`):**
   - Marked `SLAB_FORCE_INLINE` and `noexcept`.
   - If `fd_ == -1` (guarded by `SL_EXPECT_FALSE`), it fails open and returns `true`.
   - Calls `io_uring_peek_cqe(&ring_, &cqe)` to inspect the completion queue purely in user space.
   - When a CQE is present and `cqe->res == sizeof(opaque_frame_)` (40 bytes), it reads the first 8 bytes as `uint64_t status_reg` and checks:
     - Bit 61 (`1ULL << 61`): `VAL` (status register valid)
     - Bit 58 (`1ULL << 58`): `UC` (Uncorrected Error)
   - If both bits are set, it marks the CQE seen (`io_uring_cqe_seen`) and returns `false` (uncorrected hardware fault detected).
   - Otherwise, it marks the CQE seen, calls `submit_read()` to arm the next asynchronous read, and returns `true`.
3. **Submission (`submit_read()`):**
   - Acquires an SQE via `io_uring_get_sqe(&ring_)`, prepares a 40-byte read at offset `0` from `fd_` into `opaque_frame_` via `io_uring_prep_read`, and submits it via `io_uring_submit(&ring_)`.

`mce_listener` is single-consumer/non-thread-safe by design; `check_health()` is intended to be called from a single owning thread.

## 4. Public API & Signatures
- `mce_listener::mce_listener() noexcept`: Opens `/dev/mcelog`, initializes `io_uring`, and submits the initial asynchronous read if available.
- `mce_listener::~mce_listener() noexcept`: Exits the `io_uring` queue and closes `/dev/mcelog` if open.
- `SLAB_FORCE_INLINE bool mce_listener::check_health() noexcept`: Polls `io_uring` for completed MCE frames; returns `false` if a valid uncorrected hardware error is detected, or `true` otherwise.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
