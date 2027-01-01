# Blueprint: rio_duplex.hpp

**Header:** [`include/slabflux/io/rio_duplex.hpp`](../../../include/slabflux/io/rio_duplex.hpp)

## 1. Architectural Role
`rio_duplex` is the Windows (`_WIN32` / `_WIN64`) high-performance bidirectional network I/O engine in `namespace slabflux::io`. It wraps the Winsock Registered I/O (RIO) extension API with user-space completion queue (CQ) polling, pre-registered contiguous RX/TX buffer pools, and batched `InboundConduit` / `OutboundConduit` transfers to bypass standard Winsock per-call kernel overhead.

## 2. Core Components & API Quick-Reference

- **Class `alignas(64) rio_duplex<InboundConduit, OutboundConduit>`** (non-copyable):
  - **Constants**:
    - `BUFFER_SIZE = 2048` bytes per slot
    - `MAX_SLOTS = 64` RX slots and `64` TX slots (`TOTAL_POOL_SIZE = BUFFER_SIZE * MAX_SLOTS * 2 = 262144` bytes)
    - `RX_POOL_OFFSET = 0`, `TX_POOL_OFFSET = BUFFER_SIZE * MAX_SLOTS`
  - **Constructor**:
    `explicit rio_duplex(SOCKET sock, RIO_EXTENSION_FUNCTION_TABLE& rio_table, InboundConduit& in_conduit, OutboundConduit& out_conduit, std::atomic<bool>& running) noexcept`
    Allocates `buffer_pool_` via `VirtualAlloc` (attempting `MEM_LARGE_PAGES` first, falling back to standard pages), registers it with `RIORegisterBuffer`, creates separate `ingress_cq_` and `egress_cq_` completion queues (`MAX_SLOTS` each), creates `request_queue_`, and pre-posts `MAX_SLOTS` `RIOReceive` descriptors.
  - **Destructor**:
    `~rio_duplex() noexcept` — releases `buffer_pool_` via `VirtualFree`.
  - **`void poll_ingress(RIO_EXTENSION_FUNCTION_TABLE& rio_table) noexcept`**:
    Loops while `running_sentinel_.load(std::memory_order_relaxed)` is true:
    1. Re-arms any RX slot whose `ingress_leases_[i]` state equals `2` (released by consumer) by resetting the lease to `0` and posting `RIOReceive`.
    2. Dequeues up to `MAX_SLOTS` completions via `RIODequeueCompletion` (calling `_mm_pause()` on x86-64 when empty).
    3. Casts the RX slot pointer to `transport::raw_tcp_frame*`, populates `payload_length` and `connection_id` (`static_cast<uint32_t>(socket_fd_)`), sets `ingress_leases_[slot_idx]` to `1` (locked), and packs `core::tagged_pointer::pack(static_cast<uint16_t>(slot_idx), frame)`.
    4. Pushes the batch via `ingress_conduit_.push_batch(token_batch, valid_tokens)`; any unpushed tail slots have their lease set to `2` for immediate re-arm.
  - **`void poll_egress(RIO_EXTENSION_FUNCTION_TABLE& rio_table) noexcept`**:
    Loops while `running_sentinel_.load(std::memory_order_relaxed)` is true:
    1. Reclaims completed TX slots via `RIODequeueCompletion(egress_cq_, ...)`.
    2. Pops up to `MAX_SLOTS - active_inflight_slots` `core::tagged_pointer` items from `egress_conduit_.pop_batch(...)`.
    3. Copies `raw_packet->payload_length` bytes from `raw_packet->data` into the TX buffer slot and submits via `RIOSend` with `RIO_MSG_DONT_NOTIFY` (plus `RIO_MSG_DEFER` on all but the last item in the burst).

## 3. Integration & Constraints
- **Platform Guard**: Entire header is guarded by `#if defined(_WIN32) || defined(_WIN64)` and links `ws2_32.lib`.
- **Consumer Lease Protocol**: Downstream consumers of `ingress_conduit_` must inspect the `tagged_pointer::tag()` (`slot_idx`) and transition `ingress_leases_[slot_idx]` to `2` once processing finishes so `poll_ingress` can re-arm the slot.
- **Buffer Bounds**: Payloads exceeding `BUFFER_SIZE` (`2048` bytes, minus `raw_tcp_frame` header overhead on RX) are not bounds-checked in the hot path.
- **Header & Dependencies**: [`include/slabflux/io/rio_duplex.hpp`](../../../include/slabflux/io/rio_duplex.hpp), [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp), [`include/slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp).
