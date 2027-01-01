# Foundation: mirrored_journal.hpp

**Header:** [`include/slabflux/io/mirrored_journal.hpp`](../../../include/slabflux/io/mirrored_journal.hpp)

## 1. Theoretical & Hardware Foundation

`mirrored_journal.hpp` implements synchronous-durability dual-device replication (RAID-1 style mirroring) using two isolated `io_uring` instances so a stall on one storage device does not block submissions to the other:

- **Direct Synchronous Storage Writes:** Both backing files (`fd_primary_`, `fd_secondary_`) are opened with `O_CREAT | O_WRONLY | O_DIRECT | O_DSYNC`, bypassing the VFS page cache and ensuring device-level data integrity on write completion.
- **Independent SQPOLL Rings:** Two separate `io_uring` instances (`ring_primary_`, `ring_secondary_`, queue depth 128) are initialized with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` pinned to distinct cores (`primary_cpu`, `secondary_cpu`).
- **Selective Wakeup & Raw CQ Harvesting:** `persist_event` prepares identical `io_uring_prep_write` SQEs at `file_offset_` on both rings, loads `sq.kflags` with `::io_uring_smp_load_acquire`, and calls `uring_shim::submit` only for the ring(s) reporting `IORING_SQ_NEED_WAKEUP`. `poll_completions()` advances both completion queues directly via `::io_uring_smp_load_acquire` on `cq.khead`/`cq.ktail` and `::io_uring_smp_store_release` on `cq.khead`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/mirrored_journal.hpp`](../../../include/slabflux/io/mirrored_journal.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::io`):**
  - `template<typename T> class alignas(64) mirrored_journal`:
    - `static constexpr std::size_t MAX_BURST_SIZE = 32`
    - `mirrored_journal(const char* p1, const char* p2, int primary_cpu, int secondary_cpu) noexcept`
    - `void poll_completions() noexcept`: harvests CQEs on `ring_primary_` and `ring_secondary_`.
    - `void persist_event(const void* data, size_t len) noexcept`: submits parallel writes to both `fd_primary_` and `fd_secondary_` at `file_offset_`, then increments `file_offset_ += len`.

## 3. References

1. **Patterson, D. A., Gibson, G., & Katz, R. H.** (1988). *A Case for Redundant Arrays of Inexpensive Disks (RAID)*. SIGMOD.
2. **Axboe, J.** (2019). *Efficient IO with io_uring*. Linux Kernel Archives.
