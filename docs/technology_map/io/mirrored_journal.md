# SlabFlux I/O: Mirrored Journal ([`slabflux/io/mirrored_journal.hpp`](../../../include/slabflux/io/mirrored_journal.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Writing to a single NVMe or block device leaves the event journal vulnerable to single-drive hardware failure, while software RAID or synchronous dual-write loops either add kernel block-layer overhead or stall the producer thread on the slower drive's syscall latency.
- **What It Is For & Where It Fits:** `mirrored_journal` provides physical RAID-1 style redundancy at the application I/O boundary by dispatching identical `O_DIRECT | O_DSYNC` writes in parallel to two independent `io_uring` instances (`ring_primary_` and `ring_secondary_`), each backed by its own pinned `IORING_SETUP_SQPOLL` thread. Upstream single-producer pipelines call `persist_event()` to mirror outbound events across two separate devices without blocking on syscalls or double-kicking active rings. Use this component when durable event persistence must survive a single-device failure with minimal hot-path latency.

## 1. Architectural Overview
- **Namespace**: `slabflux::io`
- **Role in SlabFlux**: Provides physical RAID-1 style redundancy by writing outbound journal events simultaneously to two independent NVMe/block devices using separate `io_uring` instances, ensuring survival against single-drive failure.
- **Execution & Concurrency Model**: Single-producer user-space submission paired with two independent kernel-side `IORING_SETUP_SQPOLL` + `IORING_SETUP_SQ_AFF` threads pinned to `primary_cpu` and `secondary_cpu`. A stall on one drive does not force a synchronous syscall on the other.

## 2. Data Structures, Memory Layout & Alignment
- **`template<typename T> class alignas(64) mirrored_journal`**:
  - Cache-line aligned (`alignas(64)`).
  - Private fields:
    - `int fd_primary_{-1}` — File descriptor for primary journal target (`O_CREAT | O_WRONLY | O_DIRECT | O_DSYNC`, mode `0644`).
    - `int fd_secondary_{-1}` — File descriptor for secondary journal target (`O_CREAT | O_WRONLY | O_DIRECT | O_DSYNC`, mode `0644`).
    - `io_uring ring_primary_{}` — Primary `io_uring` instance (queue depth `128`).
    - `io_uring ring_secondary_{}` — Secondary `io_uring` instance (queue depth `128`).
    - `uint64_t file_offset_{0}` — Monotonic byte write offset shared across both files.
    - `static constexpr std::size_t MAX_BURST_SIZE = 32`

## 3. Algorithms, Concurrency & Invariants
- **Independent Ring Setup**:
  - Constructor opens `p1` and `p2` with `O_DIRECT | O_DSYNC` for kernel page-cache bypass and data-sync durability, and initializes `ring_primary_` and `ring_secondary_` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` bound to `primary_cpu` and `secondary_cpu` respectively.
  - Destructor tears down both rings via `io_uring_queue_exit` and closes valid file descriptors (`>= 0`).
- **Dual-Ring Parallel Write (`persist_event`)**:
  1. Acquires one SQE from each ring (`uring_shim::get_sqe(&ring_primary_)` and `uring_shim::get_sqe(&ring_secondary_)`).
  2. If both SQEs are available (`__builtin_expect(sqe1 && sqe2, 1)`), prepares `io_uring_prep_write` on `fd_primary_` and `fd_secondary_` at the same `file_offset_` for `len` bytes from `data`.
  3. Performs acquire loads on both rings' SQ flags (`::io_uring_smp_load_acquire(ring_*.sq.kflags)`).
  4. **Selective Wakeup ("Double-Kick" Prevention)**: Checks `(f1 | f2) & IORING_SQ_NEED_WAKEUP` (`[[unlikely]]`) and calls `uring_shim::submit` **only** on the ring(s) whose `IORING_SQ_NEED_WAKEUP` bit is set, avoiding unnecessary syscalls on an active ring.
  5. Advances `file_offset_ += len`.
  - **Edge Case**: If either ring has no available SQE (`!sqe1 || !sqe2`), the event is not submitted to either ring and `file_offset_` is not incremented; callers must invoke `poll_completions()` periodically to prevent ring saturation.
- **Raw CQE Reclamation (`poll_completions`)**:
  - For each ring independently, reads `cq.khead` and `cq.ktail` with `::io_uring_smp_load_acquire`. If `head != tail`, advances `cq.khead` directly to `tail` via `::io_uring_smp_store_release`, reclaiming all completed CQEs in O(1) without per-CQE inspection.

## 4. Public API & Signatures
- `template<typename T> class alignas(64) mirrored_journal`
  - `mirrored_journal(const char* p1, const char* p2, int primary_cpu, int secondary_cpu) noexcept`
  - `~mirrored_journal() noexcept`
  - `inline void poll_completions() noexcept` — Reclaims completed CQE slots from both `ring_primary_` and `ring_secondary_`.
  - `inline void persist_event(const void* data, size_t len) noexcept` — Submits parallel `io_uring_prep_write` operations to both devices at `file_offset_` and advances `file_offset_` by `len`.

## 5. Internal Dependencies
- [`slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp)
- [`slabflux/net/wire_frame_lsn.hpp`](../../../include/slabflux/net/wire_frame_lsn.hpp)
- [`slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
