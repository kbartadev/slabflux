# SlabFlux I/O: Windows RIO Duplex ([`slabflux/io/rio_duplex.hpp`](../../../include/slabflux/io/rio_duplex.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard Windows Winsock (`WSARecv`/`WSASend` or `select`/IOCP) incurs per-packet kernel transitions, buffer locking/unlocking on every I/O operation, and NDIS buffer copies, creating high tail latency and CPU overhead under bursty full-duplex TCP traffic.
- **What It Is For & Where It Fits:** `rio_duplex` is SlabFlux's full-duplex Windows Registered I/O (RIO) transport adapter for a single `SOCKET`. It pre-allocates and kernel-registers a contiguous RX/TX buffer pool (`VirtualAlloc` + `RIORegisterBuffer`), bridging inbound `RIOReceive` completions to `InboundConduit` (`transport::raw_tcp_frame` via `core::tagged_pointer`) and draining `OutboundConduit` into batched `RIOSend` descriptors with deferred NIC doorbell notifications (`RIO_MSG_DEFER`). Use this component on Windows when a single bidirectional socket needs low-overhead, zero-copy RX and doorbell-batched TX over separate ingress and egress polling loops.

## 1. Architectural Overview
- **Namespace**: `slabflux::io`
- **Platform Guard**: Compiled only on Windows (`#if defined(_WIN32) || defined(_WIN64)`).
- **Role in SlabFlux**: Provides a full-duplex Windows Registered I/O (RIO) transport engine bridging a Winsock `SOCKET` with `InboundConduit` (RX) and `OutboundConduit` (TX) lock-free queues. Pre-allocates and kernel-registers a contiguous RX/TX buffer pool to eliminate per-packet syscall and NDIS buffer-copy overhead.
- **Execution & Concurrency Model**: `poll_ingress` and `poll_egress` are blocking spin loops driven by `running_sentinel_`, polling separate `RIO_CQ` completion queues (`ingress_cq_`, `egress_cq_`). Ingress slots are coordinated with the downstream consumer via `std::atomic<uint32_t> ingress_leases_[MAX_SLOTS]` using `std::memory_order_relaxed` operations. Non-copyable and non-movable.

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename InboundConduit, typename OutboundConduit> class alignas(64) rio_duplex`**:
  - **Public Constants**:
    - `static constexpr std::size_t BUFFER_SIZE = 2048`
    - `static constexpr std::size_t MAX_SLOTS = 64`
  - **Pool Partitioning Constants**:
    - `RX_POOL_OFFSET = 0`
    - `TX_POOL_OFFSET = BUFFER_SIZE * MAX_SLOTS` (128 KiB)
    - `TOTAL_POOL_SIZE = BUFFER_SIZE * MAX_SLOTS * 2` (256 KiB)
  - **Private Members**:
    - `SOCKET socket_fd_`
    - `RIO_CQ ingress_cq_`, `RIO_CQ egress_cq_`
    - `RIO_RQ request_queue_`
    - `RIO_BUFFERID buffer_pool_id_`
    - `InboundConduit& ingress_conduit_`, `OutboundConduit& egress_conduit_`
    - `std::atomic<bool>& running_sentinel_`
    - `char* buffer_pool_{nullptr}`
    - `alignas(64) std::atomic<uint32_t> ingress_leases_[MAX_SLOTS]`

## 3. Algorithms, Concurrency & Invariants
- **Initialization & Destruction**:
  - Allocates `TOTAL_POOL_SIZE` bytes via `VirtualAlloc` with `MEM_LARGE_PAGES`, falling back to standard `MEM_COMMIT | MEM_RESERVE` if large pages are unavailable.
  - Registers `buffer_pool_` with `RIORegisterBuffer`, creates separate `ingress_cq_` and `egress_cq_` (each sized `MAX_SLOTS`), creates `request_queue_` (`MaxOutstandingReceive = MAX_SLOTS`, `MaxOutstandingSend = MAX_SLOTS`), and pre-posts `MAX_SLOTS` `RIOReceive` descriptors pointing into the RX half of `buffer_pool_`.
  - Destructor frees `buffer_pool_` via `VirtualFree(..., 0, MEM_RELEASE)`.
- **Ingress Lease State Machine (`poll_ingress`)**:
  - Lease states for `ingress_leases_[slot_idx]`:
    - `0`: Armed in hardware RX ring.
    - `1`: Owned by downstream consumer (locked after CQE harvest).
    - `2`: Released by consumer (or zero-byte/faulty CQE or conduit push overflow); ready for re-arming.
  - Each loop iteration:
    1. Scans all `MAX_SLOTS` leases; any slot in state `2` is reset to `0` and re-posted via `RIOReceive`.
    2. Dequeues up to `MAX_SLOTS` completions from `ingress_cq_`. If `0`, executes `_mm_pause()` (on x86-64) and continues.
    3. For `bytes_transferred > 0`, overlays `transport::raw_tcp_frame` in-place on the RX slot, sets `payload_length` and `connection_id`, sets lease to `1`, and packs `core::tagged_pointer::pack(static_cast<uint16_t>(slot_idx), frame)` into `token_batch`. For `bytes_transferred == 0`, sets lease to `2`.
    4. Pushes `token_batch` via `ingress_conduit_.push_batch(token_batch, valid_tokens)`. Any unpushed tail tokens (`[pushed, valid_tokens)`) have their slot lease reverted to `2` for immediate re-arming.
- **Egress Loop (`poll_egress`)**:
  1. If `active_inflight_slots > 0`, dequeues completions from `egress_cq_` and decrements `active_inflight_slots`.
  2. If `active_inflight_slots >= MAX_SLOTS`, executes `_mm_pause()` and continues.
  3. Pops up to `MAX_SLOTS - active_inflight_slots` `core::tagged_pointer` items from `egress_conduit_.pop_batch`.
  4. Copies each `raw_tcp_frame::data` (`payload_length` bytes) into TX slot `(active_inflight_slots + i) % MAX_SLOTS` and calls `RIOSend` with `RIO_MSG_DONT_NOTIFY` plus `RIO_MSG_DEFER` on all frames except the final frame in the batch, amortizing the NIC doorbell strike.

## 4. Public API & Signatures
- `template <typename InboundConduit, typename OutboundConduit> class alignas(64) rio_duplex`
  - `explicit rio_duplex(SOCKET sock, RIO_EXTENSION_FUNCTION_TABLE& rio_table, InboundConduit& in_conduit, OutboundConduit& out_conduit, std::atomic<bool>& running) noexcept`
  - `~rio_duplex() noexcept`
  - `rio_duplex(const rio_duplex&) = delete`
  - `rio_duplex& operator=(const rio_duplex&) = delete`
  - `inline void poll_ingress(RIO_EXTENSION_FUNCTION_TABLE& rio_table) noexcept`
  - `inline void poll_egress(RIO_EXTENSION_FUNCTION_TABLE& rio_table) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
