# Foundation: I/O & Kernel-Bypass Subsystems

## 1. Theoretical & Hardware Foundation

Traditional POSIX socket and file I/O paths incur kernel context switches, page-cache copies, and per-operation descriptor lookups. SlabFlux's I/O layer eliminates these bottlenecks across Linux and Windows using two asynchronous ring architectures:
- **Linux `io_uring` with `SQPOLL` & `O_DIRECT`**: `io_uring` shares lock-free Submission Queue (SQ) and Completion Queue (CQ) rings between user space and kernel space. Enabling `IORING_SETUP_SQPOLL` (and optional `IORING_SETUP_SQ_AFF`) offloads submission polling to a pinned kernel thread, avoiding syscalls on steady-state writes unless `IORING_SQ_NEED_WAKEUP` is set. Opening journal files with `O_DIRECT` bypasses the OS page cache for direct NVMe writes, while 2 MiB HugePage + `mlock` backing prevents page faults.
- **Windows Registered I/O (RIO) & Doorbell Batching**: Windows `RIO_EXTENSION_FUNCTION_TABLE` (`RIORegisterBuffer`, `RIOCreateCompletionQueue`, `RIOCreateRequestQueue`) pre-registers physically contiguous/large-page memory (`MEM_LARGE_PAGES`) with the network stack, enabling zero-copy DMA into fixed slots. On egress, `RIO_MSG_DONT_NOTIFY` suppresses completion interrupts and `RIO_MSG_DEFER` batches descriptor appends so the NIC/PCIe doorbell is struck once per burst.

## 2. Grounding in Codebase

- **Headers:**
  - [`include/slabflux/io/io_uring_durable_journal.hpp`](../../../include/slabflux/io/io_uring_durable_journal.hpp)
  - [`include/slabflux/io/rio_ingress.hpp`](../../../include/slabflux/io/rio_ingress.hpp)
  - [`include/slabflux/io/rio_egress.hpp`](../../../include/slabflux/io/rio_egress.hpp)
  - [`include/slabflux/io/rio_duplex.hpp`](../../../include/slabflux/io/rio_duplex.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::io`):**
  - `uring_sqe_aggregator<T>` (`io_uring_durable_journal.hpp`): `write_pulse(...)` and `sync_pulse(...)` prepare `io_uring_prep_write` and `io_uring_prep_fsync` SQEs.
  - `io_uring_durable_journal<EventType, JournalSizeBytes>` (`alignas(64)`): Opens the journal with `O_CREAT | O_RDWR | O_DIRECT` (enforcing `JournalSizeBytes % 512 == 0`), maps memory with `MAP_HUGETLB | MAP_HUGE_2MB | MAP_LOCKED` (with fallbacks) + `mlock`, initializes `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` (falling back to `IORING_SETUP_SQPOLL`), and provides `reserve_slot()`, `commit_slot()`, `poll_completions()`, and `force_flush()`.
  - `rio_ingress<TargetConduit, TotalSlots>` (`rio_ingress.hpp`, `alignas(64)`): Power-of-two `TotalSlots` (default 128), `SLOT_STRIDE = 2048`, `alignas(64) struct ingress_slot` with `std::atomic<uint32_t> leased`, and `poll_ingress()` batch-pushing `tagged_pointer`s into `TargetConduit`.
  - `rio_egress<TargetConduit, PoolType, MaxSlots>` (`rio_egress.hpp`, `alignas(64)`): Power-of-two `MaxSlots` (default 64), `MAX_BURST_SIZE = 32`, `poll_egress()` dequeuing completions, popping batches from `TargetConduit`, and batching `RIOSend` with `RIO_MSG_DONT_NOTIFY | RIO_MSG_DEFER`.
  - `rio_duplex<InboundConduit, OutboundConduit>` (`rio_duplex.hpp`, `alignas(64)`): `BUFFER_SIZE = 2048`, `MAX_SLOTS = 64`, separate `ingress_cq_` and `egress_cq_`, `ingress_leases_[MAX_SLOTS]`, `poll_ingress()`, and `poll_egress()`.

## 3. References

1. Corbet, Jonathan. "Ringing in a new asynchronous I/O API", LWN.net, 2019.
