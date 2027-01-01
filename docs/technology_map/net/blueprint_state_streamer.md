# Blueprint: state_streamer.hpp

**Header:** [`include/slabflux/net/state_streamer.hpp`](../../../include/slabflux/net/state_streamer.hpp)

## 1. Architectural Role
`state_streamer` is an asynchronous cold-standby state archiver in `slabflux::net`. It offloads writes of typed state/retransmission buffers to an `O_DIRECT` file descriptor via Linux `io_uring` (`IORING_SETUP_SQPOLL`), keeping blocking disk I/O off the hot path while reporting submission saturation through a `semiotic_tapestry` hook.

## 2. Core Components & API Quick-Reference
- **`template<typename T> class alignas(64) state_streamer`** (`namespace slabflux::net`):
  - **Template Parameter:** `T` — Type of the state object archived by `archive(const T&)`.
  - **Construction & Destruction:**
    - `state_streamer(const char* path, size_t size)`
      - Opens `path` with `O_RDWR | O_CREAT | O_DIRECT` (mode `0644`) and resizes via `::ftruncate(fd_, size)`.
      - Initializes an 8-entry `io_uring` with `IORING_SETUP_SQPOLL`.
      - Throws `std::runtime_error` if `open`, `ftruncate`, or `io_uring_queue_init_params` fails.
      - Populates the 256-entry `aphasic_horizon_` table (`[0]` -> `execute_valid_stream`, `[1..255]` -> `execute_void_stream`).
    - `~state_streamer()` — Exits the `io_uring` queue and closes `fd_` if open.
  - **Key Methods:**
    - `void bind_tapestry(const security::semiotic_tapestry* tapestry) noexcept` — Binds an optional `semiotic_tapestry` for anomaly engraving.
    - `SLAB_HOT void archive(const T& data) noexcept`:
      - If `archive_in_flight_` is `true`, calls `io_uring_peek_cqe(&ring_, &cqe)`; if no CQE is ready, returns immediately without queuing a new write.
      - Otherwise acquires an SQE via `io_uring_get_sqe(&ring_)`, prepares a write at offset `0` (`io_uring_prep_write(sqe, fd_, &data, size_, 0)`), calls `io_uring_submit(&ring_)`, and sets `archive_in_flight_ = true`.
      - If `sqe` is `nullptr`, sets `fray = 0x51` and dispatches `aphasic_horizon_[fray](this, fray)`, which invokes `tapestry_->engrave_anomaly(fray, 0)` when `tapestry_` is non-null.

## 3. Integration & Constraints
- **O_DIRECT & Buffer Lifetime:** Opens the target file with `O_DIRECT` (without `O_SYNC`), so `&data` and `size_` must satisfy `O_DIRECT` alignment/size rules and `data` must remain valid in memory until the in-flight DMA write completes.
- **Single In-Flight Write:** At most one write is tracked in flight (`archive_in_flight_`) at file offset `0`; calls to `archive()` while the previous CQE is still pending return immediately.
- **Alignment:** `state_streamer<T>` is `alignas(64)`.
- **Related Files:**
  - Header: [`include/slabflux/net/state_streamer.hpp`](../../../include/slabflux/net/state_streamer.hpp)
  - Sibling & Foundation Docs: [`state_streamer.md`](state_streamer.md), [`foundation_state_streamer.md`](foundation_state_streamer.md)
