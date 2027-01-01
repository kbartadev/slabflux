# SlabFlux IO: RIO Ingress ([`slabflux/io/rio_ingress.hpp`](../../../include/slabflux/io/rio_ingress.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard Windows socket receive paths allocate or re-pin buffers per packet and wake kernel threads on every completion, causing high jitter and memory-copy overhead when ingesting high-rate TCP streams.
- **What It Is For & Where It Fits:** `rio_ingress` is SlabFlux's dedicated Windows Registered I/O (RIO) inbound network harvesting boundary. It allocates a contiguous, cache-aligned array of `ingress_slot` descriptors via `VirtualAlloc`, registers them once with `RIORegisterBuffer`, and runs a dedicated `poll_ingress()` spin loop that frames received payloads into `transport::raw_tcp_frame` in-place, coordinates ownership via per-slot `leased` atomics, and pushes vectorized batches of `core::tagged_pointer` (or security-wrapped) tokens into `TargetConduit`. Use it on Windows when inbound socket harvesting is pinned to a dedicated ingress core feeding a downstream lock-free conduit.

## 1. Architectural Overview
- **Namespace**: `slabflux::io`
- **Platform Guard**: Compiled only on Windows (`#if defined(_WIN32) || defined(_WIN64)`).
- **Role in SlabFlux**: Zero-copy Windows Registered I/O (RIO) inbound network harvesting boundary. Allocates a contiguous array of cache-aligned `ingress_slot` descriptors via `VirtualAlloc`, registers the matrix with the Windows network stack, and pushes `core::tagged_pointer` (or security-wrapped) tokens into `TargetConduit` in vectorized batches.
- **Execution & Concurrency Model**: `poll_ingress` runs a continuous spin loop (until `running_sentinel_` becomes `false`) pinned to a dedicated ingress core. Slot ownership between the ingress producer and downstream consumer is coordinated via per-slot `std::atomic<uint32_t> leased` flags (`memory_order_relaxed`). Non-copyable and non-movable.

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename TargetConduit, std::size_t TotalSlots = 128> class alignas(64) rio_ingress`**:
  - **Compile-Time Constraint**: `static_assert((TotalSlots & (TotalSlots - 1)) == 0, "RIO Ring Slots must be an exact power of 2");`
  - **Public Constants**:
    - `static constexpr std::size_t SLOT_STRIDE = 2048`
    - `static constexpr std::size_t MASK = TotalSlots - 1`
  - **`struct alignas(64) ingress_slot`**:
    - `transport::raw_tcp_frame frame`
    - `alignas(8) std::atomic<uint32_t> leased{0}`
    - `char padding[SLOT_STRIDE - sizeof(transport::raw_tcp_frame) - sizeof(std::atomic<uint32_t>)]`
  - **Private Members**:
    - `SOCKET socket_fd_`
    - `RIO_CQ completion_queue_`
    - `RIO_RQ request_queue_`
    - `RIO_BUFFERID registered_buffer_id_`
    - `TargetConduit& interconnect_conduit_`
    - `std::atomic<bool>& running_sentinel_`
    - `ingress_slot* rio_buffer_pool_{nullptr}`
    - `alignas(64) std::size_t next_arm_index_{0}`
    - `alignas(64) uint64_t total_ingressed_{0}`
    - `static constexpr std::size_t MAX_BURST_SIZE = 32`

## 3. Algorithms, Concurrency & Invariants
- **Initialization & Destruction**:
  - Allocates `sizeof(ingress_slot) * TotalSlots` bytes via `VirtualAlloc` preferring `MEM_LARGE_PAGES`, with fallback to standard `MEM_COMMIT | MEM_RESERVE`.
  - Registers the pool with `RIORegisterBuffer`, creates `completion_queue_` (size `TotalSlots`), creates `request_queue_` (`MaxOutstandingReceive = 1`, `MaxOutstandingSend = TotalSlots`), placement-constructs each `ingress_slot`, and posts `TotalSlots` `RIOReceive` descriptors targeting `offsetof(ingress_slot, frame.data)` with length `sizeof(transport::raw_tcp_frame::data)`.
  - Destructor explicitly invokes `~ingress_slot()` for all `TotalSlots` slots and frees `rio_buffer_pool_` via `VirtualFree(..., 0, MEM_RELEASE)`.
- **Ingress Harvesting Loop (`poll_ingress`)**:
  1. **Asynchronous Slot Refill**: Scans up to `MAX_BURST_SIZE` slots starting at `next_arm_index_` (masked by `MASK`). Any slot with `leased == 2` is reset to `0`, re-posted to `RIOReceive`, and advances `next_arm_index_ = (slot_to_check + 1) & MASK`.
  2. **Completion Dequeue**: Calls `RIODequeueCompletion(completion_queue_, results, MAX_BURST_SIZE)`. If `0`, executes `_mm_pause()` (on x86-64) and continues.
  3. **In-Place Framing & Token Packaging**:
     - For `bytes_transferred > 0`: populates `active_slot.frame.payload_length` and `active_slot.frame.connection_id`, sets `active_slot.leased = 1`, and packs `core::tagged_pointer::pack(transport::raw_tcp_frame::ID, &active_slot.frame)`.
     - For `bytes_transferred == 0` (disconnect/empty frame): sets `active_slot.leased = 2` and packs `core::tagged_pointer::pack(0, nullptr)`.
     - Uses `if constexpr` to embed `total_ingressed_ + i` via `embed_symmetry(...)` or `anchor_to_lightcone(...)` if supported by `TargetConduit::value_type`, otherwise stores `packed` directly. Increments `total_ingressed_ += dequeue_count`.
  4. **Vectorized Conduit Push & Drop Recovery**: Calls `interconnect_conduit_.push_batch(token_batch, dequeue_count)`. For any unpushed tokens `[pushed_count, dequeue_count)` with a non-null frame pointer, recovers the enclosing `ingress_slot*` via `offsetof(ingress_slot, frame)` and sets `leased = 2` for immediate re-arming.

## 4. Public API & Signatures
- `template <typename TargetConduit, std::size_t TotalSlots = 128> class alignas(64) rio_ingress`
  - `static constexpr std::size_t SLOT_STRIDE = 2048`
  - `static constexpr std::size_t MASK = TotalSlots - 1`
  - `struct alignas(64) ingress_slot`
  - `explicit rio_ingress(SOCKET sock, RIO_EXTENSION_FUNCTION_TABLE& rio_table, TargetConduit& conduit, std::atomic<bool>& running) noexcept`
  - `~rio_ingress() noexcept`
  - `rio_ingress(const rio_ingress&) = delete`
  - `rio_ingress& operator=(const rio_ingress&) = delete`
  - `inline void poll_ingress(RIO_EXTENSION_FUNCTION_TABLE& rio_table) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
