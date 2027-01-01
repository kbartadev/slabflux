# SlabFlux Core: Snapshot Engine (`snapshot.hpp` / [`snapshot_engine.hpp`](../../../include/slabflux/core/snapshot_engine.hpp))

## 1. Architectural Overview
Standard synchronous file I/O (`write`/`fsync`) or buffered OS page-cache writes stall the calling compute thread on kernel locks, dirty-page writeback, and NVMe completion latency, causing severe tail-latency spikes. Serializing or copying large in-memory state on the hot path also introduces memory-bandwidth overhead and allocation jitter.

`slabflux::compute::snapshot_manager<StateLogic>` solves this by providing non-blocking, `O_DIRECT | O_SYNC` state persistence and cold recovery backed by Linux `io_uring` with `IORING_SETUP_SQPOLL`. It bypasses the OS page cache and submits asynchronous gathered writes (`writev`) directly to block storage so compute threads never stall waiting on NVMe I/O. It is used by SlabFlux compute engines (`branchless_engine` in `simd_engine.hpp`) and runtime environments (`rte/environment.hpp`, `rte/exit.hpp`) to periodically checkpoint page-aligned state without stalling execution and to restore state on startup.

## 2. Data Structures, Memory Layout & Alignment
```cpp
template<typename StateLogic>
class snapshot_manager {
    static_assert(alignof(StateLogic) >= 4096, "State must be page-aligned for O_DIRECT");
    static_assert(sizeof(StateLogic) % 512 == 0, "State size must be a multiple of logical block size (512b) for O_DIRECT IO");

private:
    int fd_{ -1 };
    size_t buffer_len_{ 0 };
    struct io_uring ring_;
    StateLogic* shadow_state_{ nullptr };
    bool snapshot_in_flight_{ false };
    alignas(4096) uint64_t header_lsn_{ 0 };
    iovec write_vecs_[2]{};
};
```

- **Compile-Time `O_DIRECT` Constraints**:
  - `alignof(StateLogic) >= 4096` (page-aligned for direct DMA).
  - `sizeof(StateLogic) % 512 == 0` (logical 512-byte sector multiple).
- **`header_lsn_` (`alignas(4096)`)**: Page-aligned 64-bit LSN written as a 4096-byte header block (`write_vecs_[0]`).
- **`shadow_state_`**: Anonymous `mmap` region sized `4096 + sizeof(StateLogic)` rounded up to a 2 MiB boundary, registered with `io_uring_register_buffers`.

## 3. Algorithms, Concurrency & Invariants
- **Initialization**: Opens `path` with `O_CREAT | O_RDWR | O_DIRECT | O_SYNC` (mode `0644`), initializes a 16-entry `io_uring` with `IORING_SETUP_SQPOLL`, and allocates `shadow_state_` via `MAP_HUGETLB | MAP_HUGE_2MB` (falling back to standard `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE | MAP_LOCKED` on failure) plus `madvise(..., MADV_HUGEPAGE | MADV_DONTDUMP)` on non-Windows targets. Throws `std::bad_alloc` if both `mmap` attempts fail; calls `slabflux::core::handle_critical_error` on `open`, `io_uring_queue_init_params`, or `io_uring_register_buffers` failure.
- **Non-Overlapping Async Snapshot (`async_snapshot`)**:
  - If `snapshot_in_flight_` is `true`, probes `io_uring_peek_cqe(&ring_, &cqe)`. If no CQE is ready, returns immediately without queuing a new write; if ready, marks `io_uring_cqe_seen` and clears `snapshot_in_flight_`.
  - Sets `header_lsn_ = lsn` and submits a zero-copy `io_uring_prep_writev` at offset `0` with `write_vecs_[0]` (`&header_lsn_`, `4096` bytes) and `write_vecs_[1]` (`&live_state`, `sizeof(StateLogic)` bytes), then calls `io_uring_submit(&ring_)` and sets `snapshot_in_flight_ = true`. Assumes `live_state` remains stable (e.g., double-buffered read-only replica) for the duration of the DMA transfer.
- **Recovery (`restore`)**: Annotated `SLAB_COLD`; reads `sizeof(StateLogic)` bytes from `fd_` at offset `sizeof(uint64_t)` via `::pread`.

## 4. Public API & Signatures
```cpp
namespace slabflux::compute {
    template<typename StateLogic>
    class snapshot_manager {
    public:
        snapshot_manager(const char* path);
        SLAB_HOT void async_snapshot(const StateLogic& live_state, uint64_t lsn) noexcept;
        SLAB_COLD void restore(StateLogic& target_state);
        ~snapshot_manager();
    };
}
```

## 5. Internal Dependencies
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
