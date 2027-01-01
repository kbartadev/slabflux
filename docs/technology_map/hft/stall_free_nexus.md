# SlabFlux HFT: Stall-Free Nexus ([`slabflux/hft/stall_free_nexus.hpp`](../../../include/slabflux/hft/stall_free_nexus.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** Standard POSIX socket loops (`epoll_wait` + `recv`) incur syscall transitions, kernel-to-user buffer copies, and scheduler wakeups on every receive batch. Naive `io_uring` wrappers that allocate buffers per CQE, process one completion at a time, or parse headers byte-by-byte with scalar branches still stall the pipeline and pollute L1 cache.
- **What It Is For & Where It Fits:** Serves as SlabFlux's zero-copy `io_uring` network ingestion loop for HFT hot paths. It pairs a kernel-polled `io_uring` instance (`SQPOLL`) and registered `io_uring_buf_ring` backed by an external `core::pool<char, PoolCapacity>` with AVX2 verb/payload framing (`slabflux::hw::tzcnt_32` / `tzcnt_64`), dispatching batches of up to 8 completions directly to a caller-supplied `BusinessLogic::on_fast_path(method, payload)`. Use it when building a single-issuer, core-pinned network ingress loop that requires bounded-latency multishot socket reads without heap allocation.

## 1. Architectural Overview
Namespace: `slabflux::hft` (with `using namespace core;`)

`stall_free_nexus` is a zero-copy `io_uring` network ingestion engine designed for HFT hot paths. It configures an `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF | IORING_SETUP_SINGLE_ISSUER` ring pinned to a caller-specified CPU core, registers a `io_uring_buf_ring` backed by a `core::pool<char, PoolCapacity>`, arms multishot receives (`io_uring_prep_recv_multishot` with `IOSQE_BUFFER_SELECT`), and dispatches batches of up to 8 CQEs per poll cycle using AVX2 (`_mm256_*`) framing to `BusinessLogic::on_fast_path(method, payload)`.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename BusinessLogic, size_t PoolCapacity = 1024> struct alignas(64) stall_free_nexus`
- **Alignment**: `alignas(64)` on the struct and `alignas(64)` on `idle_polls_` to isolate the hot backoff counter from ring metadata.
- **Constants**:
  - `SPIN_THRESHOLD = 1024`: Number of `_mm_pause()` idle polls before entering the sustained busy-wait loop.
  - `BUFFER_GROUP_ID = 1`: `io_uring` registered buffer group ID.
  - `BATCH_LIMIT = 8`: Maximum CQEs processed per `poll_and_execute()` invocation.
- **Members**:
  - `io_uring ring`: Kernel `io_uring` instance (`cq_entries = 4096`, `entries = 2048`).
  - `io_uring_buf_ring* buf_ring_`: Kernel-shared ring buffer for zero-copy buffer selection.
  - `pool<char, PoolCapacity>& memory_pool`: External buffer pool supplying 1024-byte slots (`get_raw_ptr_by_id`).
  - `BusinessLogic& logic`: Target domain handler exposing `on_fast_path(std::string_view, std::string_view)`.
  - `alignas(64) uint64_t idle_polls_{0}`: Consecutive empty-CQ poll counter.
  - `unsigned buf_ring_tail_{0}`: Running tail offset for `io_uring_buf_ring_add`.

## 3. Algorithms & Invariants
- **Initialization (Constructor)**:
  - Initializes `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF | IORING_SETUP_SINGLE_ISSUER`, `sq_thread_cpu = cpu_core`, `cq_entries = 4096`, and `entries = 2048`.
  - Allocates `buf_ring_` via `io_uring_setup_buf_ring` for `memory_pool.capacity()` buffers, registers each 1024-byte slot (`0 .. capacity()-1`), and advances the ring.
  - Submits an initial `io_uring_prep_recv_multishot` SQE on `fd = 0` with `IOSQE_BUFFER_SELECT`.
- **Socket Arming (`arm_socket`)**: Preps and submits a multishot receive SQE for `fd` using `BUFFER_GROUP_ID` and `IOSQE_BUFFER_SELECT`.
- **Adaptive Backoff (`apply_backoff`)**:
  - For `idle_polls_ < SPIN_THRESHOLD` (1024), executes `_mm_pause()` and returns.
  - Beyond `SPIN_THRESHOLD`, spins on `io_uring_smp_load_acquire(ktail) == current_val` with `_mm_pause()`.
- **Batch Polling & AVX2 Dispatch (`poll_and_execute`)**:
  - Reads `tail` with `io_uring_smp_load_acquire(ring.cq.ktail)` and `head = *ring.cq.khead`. If empty, calls `apply_backoff` and returns; otherwise resets `idle_polls_ = 0`.
  - Processes `batch_count = min(tail - head, BATCH_LIMIT)` CQEs (`#pragma GCC unroll 8`):
    - Extracts buffer ID `bid = cqe->flags >> IORING_CQE_BUFFER_SHIFT` and resolves `ptr = memory_pool.get_raw_ptr_by_id(bid)`.
    - Issues `_mm_prefetch(..., _MM_HINT_T0)` for the next CQE's buffer.
    - Loads the first 32 bytes via `_mm256_load_si256` and scans for `' '` using `_mm256_cmpeq_epi8` + `_mm256_movemask_epi8` + `slabflux::hw::tzcnt_32`.
    - **Protocol Invariant**: If a space is found at `space1_idx <= 4` (short verb such as `GET`, `PUB`, `NEW`), splits into `method` (`[0, space1_idx)`) and `payload` (skipping consecutive `' '` up to `cqe->res`). Otherwise treats the entire `[0, cqe->res)` buffer as `payload` with empty `method`.
  - Iterates set bits in `valid_mask` using `slabflux::hw::tzcnt_64` and invokes `logic.on_fast_path(method, payload)`.
  - Recycles all `consumed_bids` back into `buf_ring_`, calls `io_uring_buf_ring_advance`, publishes `ring.cq.khead` with `io_uring_smp_store_release`, and wakes the SQPOLL kernel thread via `::io_uring_enter(..., IORING_ENTER_SQ_WAKEUP, nullptr)` if `IORING_SQ_NEED_WAKEUP` is set.

## 4. Public API & Signatures

```cpp
namespace slabflux::hft {

    template<typename BusinessLogic, size_t PoolCapacity = 1024>
    struct alignas(64) stall_free_nexus {
        static constexpr uint64_t SPIN_THRESHOLD = 1024;
        static constexpr uint16_t BUFFER_GROUP_ID = 1;
        static constexpr unsigned BATCH_LIMIT = 8;

        stall_free_nexus(pool<char, PoolCapacity>& p, BusinessLogic& l, unsigned cpu_core);

        void arm_socket(int fd) noexcept;
        [[gnu::always_inline]] inline void poll_and_execute() noexcept;
    };

}
```

## 5. Internal Dependencies
- [`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp) (included as `"../hw/intrinsics.hpp"`) — `slabflux::hw::tzcnt_32`, `slabflux::hw::tzcnt_64`
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp) — `core::pool`, `SLAB_FORCE_INLINE`, `SL_EXPECT_TRUE`, `SL_EXPECT_FALSE`
