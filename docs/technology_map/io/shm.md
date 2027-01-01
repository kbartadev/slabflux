# SlabFlux I/O: Shared Memory Nexus (`slabflux/io/shm.hpp`)

> **Header status:** Umbrella doc: no single `slabflux/io/shm.hpp` exists in `include/`; concrete headers are [`slabflux/io/shm_ingress.hpp`](../../../include/slabflux/io/shm_ingress.hpp), [`slabflux/io/shm_egress.hpp`](../../../include/slabflux/io/shm_egress.hpp), [`slabflux/io/shm_duplex.hpp`](../../../include/slabflux/io/shm_duplex.hpp), [`slabflux/io/shm_arena_duplex.hpp`](../../../include/slabflux/io/shm_arena_duplex.hpp), [`slabflux/io/shm_inline_duplex.hpp`](../../../include/slabflux/io/shm_inline_duplex.hpp), and [`slabflux/io/shm_journal_duplex.hpp`](../../../include/slabflux/io/shm_journal_duplex.hpp). The concrete ingress implementation documented here is [`slabflux/io/shm_ingress.hpp`](../../../include/slabflux/io/shm_ingress.hpp).

## Background & Purpose
- **Why It Exists (The Problem):** Communicating between co-located processes on the same host via loopback TCP/UDP sockets or Unix domain sockets forces data through kernel protocol stacks, `sk_buff` allocations, and `send`/`recv` syscalls, adding microseconds of latency and jitter even though both processes share physical RAM.
- **What It Is For & Where It Fits:** The Shared Memory (SHM) Nexus (`shm_ingress` and sibling `shm_*` headers) is SlabFlux's zero-copy, zero-syscall IPC ingress layer for co-located processes (such as feed handlers and strategy execution cores). `shm_ingress` maps a `slabflux::core::spsc_ring_conduit` via `slabflux::bridge::shm_bridge`, polls bursts of up to 32 events in user space, dispatches them to `PipelineLogic` (`on_vector_batch` or `on_raw_frame`), and amortizes consumer cursor updates. Use it when co-located SlabFlux processes must exchange event streams at memory-bus speeds without kernel transitions.

## 1. Architectural Overview
- **Namespace**: `slabflux::io`
- **Role in SlabFlux**: The Shared Memory (SHM) Nexus provides a zero-copy, zero-syscall Inter-Process Communication (IPC) substrate for co-located SlabFlux processes (such as feed handlers and strategy execution cores) to exchange events without traversing the kernel loopback network stack.
- **Execution & Memory Model**: `shm_ingress<EventType, Capacity, PipelineLogic>` overlays a `slabflux::core::spsc_ring_conduit<EventType, Capacity>` onto POSIX/Windows shared memory via `slabflux::bridge::shm_bridge<EventType, Capacity>`. It operates on a single-producer, single-consumer (SPSC) polling model where `poll()` is invoked in a tight user-space loop with no kernel transitions on the hot path.
- **Concurrency Model**: Cross-process wait-free SPSC synchronization. The remote producer advances the ingress cursor in shared memory, and `shm_ingress` polls and consumes bursts of up to 32 events using cached pointers and amortized cursor updates.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename EventType, size_t Capacity, typename PipelineLogic> class alignas(64) shm_ingress`
Cache-line-aligned (`alignas(64)`) IPC ingress engine:
- `bridge::shm_bridge<EventType, Capacity> bridge_`: Owns the OS shared memory mapping and lifecycle (`creator` or `joiner`).
- `PipelineLogic& logic_`: Reference to the downstream pipeline handler receiving ingested frames or vector batches.
- `slabflux::core::spsc_ring_conduit<EventType, Capacity>* wire_{nullptr}`: Cached pointer to `&bridge_.wire()`, eliminating multi-layer indirection in `poll()`.
- `alignas(64) uint64_t full_drop_count_{0}`: Dedicated cache-line-aligned counter tracking frames dropped when `logic_.on_raw_frame(...)` or `logic_.on_vector_batch(...)` returns `false`.

## 3. Algorithms, Concurrency & Invariants
1. **Burst Sizing**: `poll()` queries `wire->available_to_peek()`. If `available == 0` (hinted `SL_EXPECT_FALSE`), it returns immediately. Otherwise, `burst_count` is clamped to `min(available, 32)`.
2. **Indirection Hoisting & Wrap Detection**:
   - Computes `head_idx = wire->get_egress_cursor() & (Capacity - 1)` (requires `Capacity` to be a power of two).
   - **Linear Contiguous Path (`SL_EXPECT_TRUE(head_idx + burst_count <= Capacity)`)**:
     - Fetches `const EventType* __restrict__ curr_ev = wire->get_peek_slot(0)`.
     - **Vectorized Batch Dispatch**: If `logic_.on_vector_batch(curr_ev, burst_count)` is valid (`if constexpr (requires { ... })`), dispatches the entire contiguous slice in one call; on `false`, increments `full_drop_count_ += burst_count`.
     - **Scalar Unrolled Dispatch**: Otherwise, executes a `#pragma GCC unroll 32` loop over `burst_count` slots, issuing `_mm_prefetch(reinterpret_cast<const char*>(curr_ev + 3), _MM_HINT_T0)` when `i + 3 < burst_count` (`[[likely]]`). Frame length defaults to `sizeof(EventType)` or `static_cast<std::size_t>(curr_ev->payload_length) + 8` if `curr_ev->payload_length` exists. Advances via pointer increment (`curr_ev++`) rather than index multiplication.
   - **Wrap Path**: When the burst spans the ring boundary (`head_idx + burst_count > Capacity`), falls back to per-slot `wire->get_peek_slot(i)` lookups and `logic_.on_raw_frame(*ev, len)` calls.
3. **Amortized Consumption**: Calls `wire->consume_n(burst_count)` once after the burst loop, signaling completion to the remote producer with a single atomic cursor update.

## 4. Public API & Signatures
- **Constructor**:
  ```cpp
  shm_ingress(const std::string& shm_name, ipc_role role, PipelineLogic& logic)
  ```
  Initializes `bridge_(shm_name, role)`, binds `logic_`, and caches `wire_ = &bridge_.wire()`.
- **Hot-Path Poller**:
  ```cpp
  SLAB_HOT void poll() noexcept
  ```
  Polls up to 32 available events from the shared SPSC conduit, dispatches them to `logic_`, and commits consumption via `wire->consume_n(burst_count)`.

## 5. Internal Dependencies
- [`slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
