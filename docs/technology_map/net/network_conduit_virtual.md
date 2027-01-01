# SlabFlux Net: Network Conduit Virtual ([`slabflux/net/network_conduit_virtual.hpp`](../../../include/slabflux/net/network_conduit_virtual.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard user-space TCP wrappers and naive serialization layers typically allocate per-message heap buffers, copy payloads across intermediate `std::vector` or string streams, or block on socket I/O when the peer's receive window fills. On a partial `send()` or `EWOULDBLOCK`, naive ring consumers either drop or re-enqueue frames, duplicating bytes on the wire, while virtual-dispatch event callbacks (`std::function` or virtual interfaces) introduce indirect-branch overhead on the hot path.
- **What It Is For & Where It Fits:** `network_conduit_virtual` bridges SlabFlux's userspace `virtual_tcp_socket` (Layer 4) with typed Layer 7 application event sinks. It sits above `virtual_tcp_socket` and `core::spsc_ring_conduit`, buffering outbound `wire_frame<EventType>` records in a lock-free SPSC ring with byte-offset tracking (`tx_inflight_offset_`) for partial-send resumption and reassembling inbound byte streams in a 64-byte-aligned staging buffer before compile-time (`if constexpr`) dispatch to a sink (`process`, `on_event`, or `on`). Use it whenever an application component needs non-blocking, zero-allocation typed event streaming over a userspace `virtual_tcp_socket`.

## 1. Architectural Overview
**Namespace:** `slabflux::net`

`network_conduit_virtual` adapts a userspace `virtual_tcp_socket` into a typed, lock-free Layer 7 event conduit. It serializes outbound `EventType` messages through a single-producer single-consumer (SPSC) ring (`tx_ring_`) into `wire_frame<EventType>` records and deserializes inbound byte streams from a contiguous 64-byte-aligned RX staging buffer (`rx_buffer_`), dispatching decoded events to a compile-time-resolved sink interface.

- **Execution Model:** Non-blocking, poll-driven (`poll_tx`, `poll_rx`) with `SLAB_HOT` and `noexcept` guarantees.
- **Memory Model:** Zero dynamic allocations; TX frames are buffered in `core::spsc_ring_conduit<wire_frame<EventType>, TxCapacity>` and RX bytes are staged in `alignas(64) char rx_buffer_[RxBufferSize]`.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename EventType, size_t TxCapacity = 1024, size_t RxBufferSize = 65536> class alignas(64) network_conduit_virtual`
| Member | Type | Default | Description |
|---|---|---|---|
| `socket_` | `virtual_tcp_socket*` | `nullptr` | Non-owning pointer to the underlying virtual TCP socket. |
| `tx_ring_` | `core::spsc_ring_conduit<wire_frame<EventType>, TxCapacity>` | — | Lock-free SPSC ring holding serialized outbound `wire_frame<EventType>` items. |
| `rx_buffer_` | `alignas(64) char[RxBufferSize]` | — | Contiguous staging buffer for stream reassembly and partial-frame deserialization. |
| `rx_cursor_` | `size_t` | `0` | Number of valid unconsumed bytes currently in `rx_buffer_`. |
| `tx_inflight_offset_` | `size_t` | `0` | Byte offset within the head `tx_ring_` frame for partial-send resumption. |
| `dead_` | `bool` | `true` | Connection liveness flag; starts `true` until `bind()` or `open()`. |

## 3. Algorithms, Concurrency & Invariants

1. **Lifecycle & Connection Setup (`bind`, `open`, `mark_dead`):**
   - `bind(sock)` attaches `socket_`, clears `dead_ = false`, and resets `rx_cursor_ = 0`.
   - `open(target_ip, target_port)` initiates an active open via `socket_->connect(target_ip, target_port)` and sets `dead_ = false` when `socket_` is non-null.
   - `mark_dead()` sets `dead_ = true` and closes `socket_` if non-null.

2. **Outbound Enqueue & Partial-Send-Safe Flush (`push`, `poll_tx`):**
   - `push(ev)` returns `false` if `dead_ || !socket_`. Otherwise reserves slot `0` from `tx_ring_`, serializes `ev` via `wire_protocol<EventType>::serialize(*slot, ev)`, and calls `tx_ring_.commit_n(1)`. Returns `false` on ring-full backpressure.
   - `poll_tx()` exits early if `dead_ || !socket_ || !socket_->is_established()`.
   - Loops while `tx_ring_.available_to_peek() > 0`:
     - Peeks the head frame and attempts `socket_->send(bytes + tx_inflight_offset_, sizeof(wire_frame<EventType>) - tx_inflight_offset_)`.
     - On full-frame send (`sent == len`), resets `tx_inflight_offset_ = 0` and consumes the slot (`tx_ring_.consume_n(1)`).
     - On `sent < 0`, calls `mark_dead()` and breaks.
     - On partial send or `0` (`EWOULDBLOCK`), advances `tx_inflight_offset_ += sent` and breaks to yield until the next window update without duplicating already-sent bytes.

3. **Inbound Framing & C++20 Concept-Based Dispatch (`poll_rx`):**
   - Exits early if `dead_ || !socket_ || !socket_->is_established()`.
   - Reads up to `RxBufferSize - rx_cursor_` bytes from `socket_->recv(...)`.
   - If `read_bytes > 0`, advances `rx_cursor_`, processes `events_ready = rx_cursor_ / sizeof(wire_frame<EventType>)` complete frames:
     - Validates `frame->type_id == EventType::TYPE_ID`; on mismatch, calls `mark_dead()` and returns immediately.
     - Deserializes via `wire_protocol<EventType>::deserialize(*frame, ev)`.
     - Dispatches to `sink` using `if constexpr` Duck-Typing in priority order: `sink.process(ev)`, `sink.on_event(ev)`, or `sink.on(ev)`.
     - Compacts any trailing partial frame bytes with `std::memmove` and decrements `rx_cursor_`.
   - If `read_bytes == 0`, calls `mark_dead()` (EOF / teardown).

## 4. Public API & Signatures
```cpp
template <typename EventType, size_t TxCapacity = 1024, size_t RxBufferSize = 65536>
class alignas(64) network_conduit_virtual {
public:
    network_conduit_virtual() noexcept = default;

    SLAB_HOT void bind(virtual_tcp_socket* sock) noexcept;
    SLAB_HOT void open(uint32_t target_ip, uint16_t target_port) noexcept;
    SLAB_HOT bool push(const EventType& ev) noexcept;
    SLAB_HOT void poll_tx() noexcept;
    template <typename Sink> SLAB_HOT void poll_rx(Sink& sink) noexcept;

    SLAB_FORCE_INLINE void mark_dead() noexcept;
    SLAB_FORCE_INLINE bool is_dead() const noexcept;
};
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp)
- [`slabflux/net/virtual_tcp_socket.hpp`](../../../include/slabflux/net/virtual_tcp_socket.hpp)
- [`slabflux/net/tcp_transmission_control_block.hpp`](../../../include/slabflux/net/tcp_transmission_control_block.hpp)
- [`slabflux/net/network_conduit.hpp`](../../../include/slabflux/net/network_conduit.hpp)
