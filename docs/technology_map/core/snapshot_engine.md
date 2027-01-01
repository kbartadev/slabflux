# SlabFlux Core: Sovereign Snapshot Engine ([`snapshot_engine.hpp`](../../../include/slabflux/core/snapshot_engine.hpp))

## 1. Architectural Overview
Standard synchronous file I/O (`write`/`fsync`) or buffered OS page-cache writes stall the calling compute thread on kernel locks, dirty-page writeback, and NVMe completion latency, causing unpredictable tail-latency spikes, while copying large in-memory state to serialize it adds memory-bandwidth overhead and allocation jitter.

`slabflux::compute::snapshot_manager<StateLogic>` persists large, page-aligned in-memory state structures (`StateLogic`) to block storage asynchronously without stalling the execution hot path. It combines `O_DIRECT | O_SYNC` file I/O with a kernel-polled `io_uring` (`IORING_SETUP_SQPOLL`) submission ring to issue zero-copy gathered writes (`writev`) directly to storage, and also supports cold recovery at startup. It integrates with SlabFlux compute engines (`branchless_engine` in `simd_engine.hpp`) and runtime lifecycle management (`rte/environment.hpp`, `rte/exit.hpp`) wherever a deterministic execution loop must checkpoint state without blocking compute.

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

- **Compile-Time `static_assert` Constraints**:
  - `alignof(StateLogic) >= 4096`: Enforces 4 KiB page alignment required by `O_DIRECT`.
  - `sizeof(StateLogic) % 512 == 0`: Enforces 512-byte logical block size alignment required by `O_DIRECT`.
- **`header_lsn_` (`alignas(4096)`)**: Page-aligned 64-bit LSN field sent as the 4096-byte header vector (`write_vecs_[0]`).
- **`shadow_state_`**: 2 MiB-aligned `mmap` region (`buffer_len_` = `4096 + sizeof(StateLogic)` rounded up to a 2 MiB multiple), locked in physical RAM and registered with `io_uring_register_buffers`.
- **`write_vecs_[2]`**: Two-element `iovec` array for gathered `writev` submission (`header_lsn_` + `live_state`).

## 3. Algorithms, Concurrency & Invariants
### Initialization & Memory Residency
1. Opens `path` with `O_CREAT | O_RDWR | O_DIRECT | O_SYNC` (permissions `0644`); invokes `slabflux::core::handle_critical_error` on failure.
2. Initializes `ring_` with 16 entries and `IORING_SETUP_SQPOLL`; invokes `handle_critical_error` on failure.
3. Allocates `shadow_state_` using `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE | MAP_LOCKED | MAP_HUGETLB | MAP_HUGE_2MB`, falling back to standard locked/populated `mmap` if HugeTLB allocation fails (throwing `std::bad_alloc` if both fail).
4. On non-Windows platforms, applies `madvise(mem, buffer_len_, MADV_HUGEPAGE | MADV_DONTDUMP)`.
5. Registers the `shadow_state_` buffer with `io_uring_register_buffers(&ring_, &iov, 1)`.

### Non-Overlapping Zero-Copy `async_snapshot`
1. If `snapshot_in_flight_` is `true`, polls `io_uring_peek_cqe(&ring_, &cqe)`:
   - If a CQE is present (`== 0`), marks it seen with `io_uring_cqe_seen` and resets `snapshot_in_flight_ = false`.
   - If no CQE is ready, returns immediately, dropping the new snapshot request so I/O backpressure never stalls compute.
2. Stores `header_lsn_ = lsn`.
3. Acquires an SQE via `io_uring_get_sqe(&ring_)`. If non-null (`SL_EXPECT_TRUE(sqe)`):
   - Populates `write_vecs_[0]` with `{ &header_lsn_, 4096 }` and `write_vecs_[1]` with `{ const_cast<void*>(reinterpret_cast<const void*>(&live_state)), sizeof(StateLogic) }`.
   - Calls `io_uring_prep_writev(sqe, fd_, write_vecs_, 2, 0)` and `io_uring_submit(&ring_)`, setting `snapshot_in_flight_ = true`.
   - Assumes `live_state` is a stable (e.g., double-buffered read-only) replica while the asynchronous DMA write is in flight.

### Recovery & Teardown
- **`restore(StateLogic& target_state)`**: Annotated `SLAB_COLD`; performs `::pread(fd_, &target_state, sizeof(StateLogic), sizeof(uint64_t))`.
- **`~snapshot_manager()`**: Calls `io_uring_queue_exit(&ring_)`, closes `fd_` if open, and unmaps `shadow_state_` if non-null.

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
