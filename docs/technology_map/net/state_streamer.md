# SlabFlux Net: State Streamer ([`slabflux/net/state_streamer.hpp`](../../../include/slabflux/net/state_streamer.hpp))

## 1. Architectural Overview
Persisting large in-memory state segments (such as Retransmission Buffers) with synchronous `write()` or `fsync()` syscalls blocks the calling thread on NVMe I/O latency and pollutes the OS page cache, causing tail-latency spikes on the primary execution loop. Within `slabflux::net`, `state_streamer` serves as a cold-standby state archiver that offloads durable writes from latency-sensitive threads by asynchronously streaming fixed-size memory segments to NVMe storage over `O_DIRECT` and a dedicated `IORING_SETUP_SQPOLL` `io_uring`.

Archival operates under a single-in-flight asynchronous model (`archive_in_flight_`). `archive()` polls `io_uring_peek_cqe` without blocking; if a previous DMA write is still in flight or the SQ is saturated, the overlapping snapshot is dropped via branchless Teleological Agnosia dispatch (`aphasic_horizon_`) rather than stalling the hot path.

## 2. Data Structures, Memory Layout & Alignment
### `template<typename T> class alignas(64) state_streamer`
Cache-line-aligned (`alignas(64)`):
- `int fd_{-1}` — File descriptor opened with `O_RDWR | O_CREAT | O_DIRECT` (`0644`) and truncated to `size_`.
- `size_t size_{0}` — Byte length of the state segment written per archive call.
- `struct io_uring ring_` — Dedicated 8-entry `io_uring` configured with `IORING_SETUP_SQPOLL`.
- `bool archive_in_flight_{ false }` — Tracks whether an unacknowledged write SQE is currently pending.
- `const security::semiotic_tapestry* tapestry_{ nullptr }` — Optional anomaly recorder for submission faults.
- `using agnosia_sink_t = void (*)(state_streamer*, uint8_t)` — Function pointer type for the 256-entry dispatch table.
- `agnosia_sink_t aphasic_horizon_[256]` — Index `0` points to `execute_valid_stream`; indices `1..255` point to `execute_void_stream`.

## 3. Algorithms, Concurrency & Invariants
- **Initialization & Teardown:**
  - Opens `path` with `O_RDWR | O_CREAT | O_DIRECT` (omitting `O_SYNC` so `SQPOLL` drives background DMA flushes) and resizes via `::ftruncate(fd_, size)`. Throws `std::runtime_error` on `open`, `ftruncate`, or `io_uring_queue_init_params` failure.
  - Destructor calls `io_uring_queue_exit(&ring_)` and closes `fd_` if `fd_ >= 0`.
- **Non-Blocking Archival (`archive`):**
  1. If `archive_in_flight_` is true, calls `io_uring_peek_cqe(&ring_, &cqe)`. If a CQE is ready (`== 0`), marks `io_uring_cqe_seen` and clears `archive_in_flight_`; otherwise returns immediately so the hot path never blocks.
  2. Requests an SQE via `io_uring_get_sqe(&ring_)`.
  3. On success (`SL_EXPECT_TRUE(sqe)`), calls `io_uring_prep_write(sqe, fd_, &data, size_, 0)`, `io_uring_submit(&ring_)`, and sets `archive_in_flight_ = true` (`fray = 0`).
  4. On SQ saturation (`!sqe`), sets `fray = 0x51` (submission fault) and drops the snapshot.
  5. Dispatches `aphasic_horizon_[fray](this, fray)`, which records `tapestry_->engrave_anomaly(fray, 0)` when `fray != 0` and `tapestry_` is bound.

## 4. Public API & Signatures
- `state_streamer(const char* path, size_t size)` — Opens/truncates the backing file with `O_DIRECT`, initializes an 8-entry `SQPOLL` `io_uring`, and populates `aphasic_horizon_`; throws `std::runtime_error` on error.
- `~state_streamer()` — Exits the `io_uring` and closes `fd_`.
- `void bind_tapestry(const security::semiotic_tapestry* tapestry) noexcept` — Binds an anomaly recording tapestry.
- `SLAB_HOT void archive(const T& data) noexcept` — Polls any in-flight completion and asynchronously submits an `O_DIRECT` write of `&data` (`size_` bytes at offset `0`).

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
