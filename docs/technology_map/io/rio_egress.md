# SlabFlux IO: RIO Egress ([`slabflux/io/rio_egress.hpp`](../../../include/slabflux/io/rio_egress.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Issuing individual `send()` or unbatched `WSASend()` calls on Windows triggers a kernel transition, buffer validation/pinning, and a NIC doorbell write for every outbound packet, saturating CPU cycles and NIC submission queues under high message rates.
- **What It Is For & Where It Fits:** `rio_egress` is SlabFlux's dedicated Windows Registered I/O (RIO) outbound transmission boundary. Pinned to an outbound worker core, each `poll_egress()` call harvests completed `RIOSend` descriptors back into `PoolType`, pops bursts from `TargetConduit`, optionally unwraps compile-time security envelopes (`extract_and_decouple` or `extract_via_subsumption`), and submits zero-copy `RIOSend` descriptors over the pre-registered `PoolType` memory with `RIO_MSG_DEFER` doorbell batching. Use it on Windows when outbound socket transmission is isolated onto its own dedicated core and buffer pool.

## 1. Architectural Overview
- **Namespace**: `slabflux::io`
- **Platform Guard**: Compiled only on Windows (`#if defined(_WIN32) || defined(_WIN64)`).
- **Role in SlabFlux**: Zero-copy Windows Registered I/O (RIO) outbound transmission boundary. Consumes frame tokens from `TargetConduit`, optionally verifies/unwraps security envelopes (`extract_and_decouple` or `extract_via_subsumption`), and submits `RIOSend` descriptors pointing directly into the pre-registered `PoolType` memory fabric with hardware doorbell batching.
- **Execution & Concurrency Model**: Designed to be pinned to a single dedicated outbound worker core (`poll_egress` performs one poll-and-dispatch pass per call, unlike `rio_duplex::poll_egress` which loops internally). Core-local `inflight_count_` avoids cross-core atomics. Non-copyable and non-movable.

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename TargetConduit, typename PoolType, std::size_t MaxSlots = 64> class alignas(64) rio_egress`**:
  - **Compile-Time Constraint**: `static_assert((MaxSlots & (MaxSlots - 1)) == 0, "RIO Ring Slots must be an exact power of 2");`
  - **Constants**: `static constexpr std::size_t MAX_BURST_SIZE = 32`
  - **Private Members**:
    - `SOCKET socket_fd_`
    - `RIO_CQ completion_queue_`
    - `RIO_RQ request_queue_`
    - `RIO_BUFFERID registered_buffer_id_`
    - `TargetConduit& interconnect_conduit_`
    - `PoolType& mem_pool_`
    - `std::atomic<bool>& running_sentinel_`
    - `alignas(64) std::size_t inflight_count_{0}` — Core-local L1D-isolated inflight descriptor counter.
    - `char* cached_pool_base_{nullptr}` — Cached `mem_pool_.data()` base pointer for single-cycle offset arithmetic.

## 3. Algorithms, Concurrency & Invariants
- **Initialization**:
  - Registers `[mem_pool_.data(), mem_pool_.size_bytes())` via `RIORegisterBuffer`, creates `completion_queue_` of size `MaxSlots`, and creates `request_queue_` with `MaxSlots` max outstanding sends and receives.
- **Single-Pass Egress Cycle (`poll_egress`)**:
  1. **Completion Harvesting**: If `inflight_count_ > 0`, calls `RIODequeueCompletion(completion_queue_, results, MaxSlots)`, decrements `inflight_count_` by `comp_count`, and calls `mem_pool_.release(completed_frame_address)` for each non-null `RequestContext`.
  2. **Capacity Guard**: If `inflight_count_ >= MaxSlots`, executes `_mm_pause()` (on x86-64) and returns early.
  3. **Conduit Batch Pop**: Pops up to `min(MaxSlots - inflight_count_, MAX_BURST_SIZE)` tokens from `interconnect_conduit_.pop_batch`. Returns immediately if `count == 0`.
  4. **Compile-Time Security Unwrapping (`if constexpr`)**: Uses `current_temporal_clock = static_cast<uint32_t>(inflight_count_)`:
     - If `batch[i]` supports `extract_and_decouple(current_temporal_clock, safe_type_id)`: extracts pointer; if `safe_type_id == 0`, releases `raw_address` back to `mem_pool_` and skips transmission.
     - Else if `batch[i]` supports `extract_via_subsumption(0)`: extracts pointer; if `!raw_address`, recovers the original address from `&batch[i]` and releases it to `mem_pool_`, skipping transmission.
     - Else: extracts raw pointer directly (if `value_type` is a pointer) or via `batch[i].get_address()`.
  5. **Doorbell-Batched `RIOSend` & Failure Recovery**:
     - Computes `buffer_offset = reinterpret_cast<char*>(raw_packet) - cached_pool_base_`.
     - Sets `RIO_MSG_DONT_NOTIFY | RIO_MSG_DEFER` on all packets except the last (`i == valid_count - 1`), which clears `RIO_MSG_DEFER` to strike the NIC doorbell once for the batch.
     - If `RIOSend` returns `FALSE`, immediately releases `raw_packet` and all remaining `valid_packets[i + 1 .. valid_count - 1]` back to `mem_pool_`, sets `valid_count = i`, and breaks so `inflight_count_` only increments by the actually submitted count.

## 4. Public API & Signatures
- `template <typename TargetConduit, typename PoolType, std::size_t MaxSlots = 64> class alignas(64) rio_egress`
  - `explicit rio_egress(SOCKET sock, RIO_EXTENSION_FUNCTION_TABLE& rio_table, TargetConduit& conduit, PoolType& pool, std::atomic<bool>& running) noexcept`
  - `~rio_egress() noexcept = default`
  - `rio_egress(const rio_egress&) = delete`
  - `rio_egress& operator=(const rio_egress&) = delete`
  - `inline void poll_egress(RIO_EXTENSION_FUNCTION_TABLE& rio_table) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
- [`slabflux/security/autologous_isomorphism.hpp`](../../../include/slabflux/security/autologous_isomorphism.hpp)
