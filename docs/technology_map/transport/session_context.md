# SlabFlux Transport: Session Context ([`slabflux/transport/session_context.hpp`](../../../include/slabflux/transport/session_context.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Coupling L4/L5 stream reassembly buffers directly with L7 protocol state produces monolithic session types that cannot be reused across protocols, and placing transport cursors on the same cache line as hot L7 parser state causes false sharing and cache thrashing.
- **What It Is For & Where It Fits:** `session_context<ProtocolState, BufferCapacity>` is a protocol-agnostic L4/L5 session state container in `slabflux::transport` that pairs a fixed-capacity raw byte `buffer` (default 512 KiB) and read cursors (`accumulated_bytes`, `read_offset`) with an `alignas(64)` compile-time-injected `ProtocolState` black box. It is mutated by stateless stream execution policies (such as `tcp_stream_session`) on a single owning reactor or worker thread without locks or heap allocations. Use it as the per-session memory arena when decoupling transport stream buffering from L7 protocol state.

## 1. Architectural Overview
Namespace: `slabflux::transport`

`session_context` is a pure, protocol-agnostic Layer-4/5 transport session state window. It is completely detached from Layer-7 protocol semantics (such as HTTP, FIX, or WebSockets) to enable protocol reuse and horizontal session scaling.

- **Execution & Ownership Model**: `session_context` is a passive, single-session state container mutated by a stateless stream execution policy (such as [`tcp_stream_session`](tcp_stream_session.md)) on the owning reactor or worker thread. It performs no dynamic heap allocations and contains no internal locks or atomic synchronization primitives.
- **Memory Model**: Embeds a fixed-capacity linear byte arena (`buffer`) alongside cursor metadata and an opaque, compile-time-injected `ProtocolState` black box.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename ProtocolState, std::size_t BufferCapacity = 524288> struct alignas(64) session_context`

| Field | Type | Alignment / Default | Role |
| :--- | :--- | :--- | :--- |
| `buffer` | `char[BufferCapacity]` | Default `BufferCapacity = 524288` (512 KiB) | Contiguous raw streaming byte arena for L4/L5 reassembly. |
| `accumulated_bytes` | `std::size_t` | `{0}` | Number of unconsumed bytes currently valid in `buffer` starting at `read_offset`. |
| `read_offset` | `std::size_t` | `{0}` | Current read cursor offset (in bytes) within `buffer`. |
| `protocol_state` | `ProtocolState` | `alignas(64)` | Opaque Layer-7 parsing state injected at compile time. |

- **Cache-Line Isolation**:
  - The `session_context` struct itself is `alignas(64)` so consecutive session instances in contiguous arrays or slabs do not suffer false sharing.
  - `protocol_state` is explicitly `alignas(64)` to isolate the L7 parser's hot working state on a separate 64-byte cache-line boundary from the transport buffer and cursor fields (`accumulated_bytes`, `read_offset`).
- **Compile-Time Constraints**:
  - In `clear()`, `if constexpr (requires(ProtocolState s) { s.reset(); })` checks whether `ProtocolState` provides a `reset()` member function; otherwise `ProtocolState` must be default-constructible and move/copy-assignable (`protocol_state = ProtocolState{}`).

## 3. Algorithms, Concurrency & Invariants

- **Buffer Cursor Invariant**: Valid unconsumed stream data occupies the contiguous slice `[buffer + read_offset, buffer + read_offset + accumulated_bytes)`, bounded by `read_offset + accumulated_bytes <= BufferCapacity`.
- **State Reset (`clear()`)**:
  1. Resets `accumulated_bytes = 0` and `read_offset = 0`.
  2. Resets `protocol_state` via `protocol_state.reset()` when available at compile time, or falls back to `protocol_state = ProtocolState{}`.
- **Concurrency**: Non-atomic; intended for single-writer/single-reader access pinned to a single execution context per session.

## 4. Public API & Signatures

```cpp
namespace slabflux::transport {

template <typename ProtocolState, std::size_t BufferCapacity = 524288>
struct alignas(64) session_context {
    char buffer[BufferCapacity];
    std::size_t accumulated_bytes{0};
    std::size_t read_offset{0};
    alignas(64) ProtocolState protocol_state;

    void clear() noexcept;
};

} // namespace slabflux::transport
```

- **`void clear() noexcept`**: Clears the active transport cursors (`accumulated_bytes` and `read_offset` set to `0`) and resets `protocol_state`. Guaranteed `noexcept`.
