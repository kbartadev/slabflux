# SlabFlux Net: NACK Handler ([`slabflux/net/nack_handler.hpp`](../../../include/slabflux/net/nack_handler.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** In UDP multicast distribution, micro-bursts or switch congestion can drop packets. Naive retransmission responders that allocate recovery buffers, copy payloads through synchronous sockets, or honor unrestricted peer requests suffer from L1 cache pollution, hot-path stalls, and NACK-storm amplification when multiple peers request the same missing sequence number simultaneously.
- **What It Is For & Where It Fits:** Fulfills `nack_request` retransmission requests by reading historical frames from `retransmission_buffer` and submitting zero-copy `io_uring_prep_send_zc` operations, guarded by an `sf_node_ctx::horizon()` overrun check, an adaptive TSC-cycle squelch window, and `_mm_cldemote` cache demotion. Wired into the runtime environment (`rte/environment.hpp` as `nack_responder_`) alongside `retransmission_buffer` and `sf_node_ctx`. Use this component to serve peer gap-fill requests on UDP multicast topologies without degrading primary hot-path latency.

## 1. Architectural Overview
**Namespace:** `slabflux::net`

In UDP-based deterministic environments (e.g., multicast market data), packet loss can occur due to switch congestion or micro-bursts. `nack_handler` fulfills Negative Acknowledgement (`nack_request`) retransmission requests from peers by reading historical frames from a `retransmission_buffer` and dispatching them asynchronously via `io_uring` zero-copy send (`io_uring_prep_send_zc`), without blocking the primary execution manifold.

- **Hardware Cache Demotion:** Uses `_mm_cldemote` (when `__CLDEMOTE__` is defined, falling back to `_mm_prefetch(..., _MM_HINT_T1)`) on both `last_sent` timestamps and retransmitted `frame` pointers so retransmission traffic does not pollute the L1 cache of the real-time hot path.
- **Adaptive Squelching:** Incorporates a dynamic TSC-cycle squelch horizon (`dynamic_squelch_cycles_`) scaled by bounded LSN distance to prevent NACK storms.
- **Circular Dependency Breaking:** Forward-declares `template<typename FrameType, size_t WindowSize> class retransmission_buffer` to decouple from `causal_mesh.hpp`.

## 2. Data Structures, Memory Layout & Alignment

### `struct nack_request`
| Field | Type | Description |
|---|---|---|
| `missing_lsn` | `uint64_t` | Logical Sequence Number requested for retransmission. |
| `requester_id` | `uint32_t` | Identifier of the peer requesting the missing LSN. |

### `template<typename FrameType, size_t Window> class nack_handler`
| Member | Type | Default | Description |
|---|---|---|---|
| `buffer_` | `retransmission_buffer<FrameType, Window>&` | — | Reference to the ring/window storing previously transmitted frames and per-LSN `last_sent` timestamps. |
| `context_` | `const slabflux::core::sf_node_ctx&` | — | Node context providing the committed/active `horizon()`. |
| `ring_` | `struct io_uring&` | — | `io_uring` instance used for `io_uring_prep_send_zc` submissions. |
| `buffer_index_` | `int` | `-1` | Optional registered `io_uring` buffer index (`sqe->buf_index` is set when `buffer_index_ >= 0`). |
| `dynamic_squelch_cycles_` | `uint64_t` | `300'000` | Base squelch window in CPU TSC cycles. |

## 3. Algorithms, Concurrency & Invariants

1. **Future-LSN Overrun Guard (`on_nack_received`):**
   - Immediately returns if `req.missing_lsn >= context_.horizon()`, preventing fulfillment of NACKs for LSNs not yet logically committed by the local engine.

2. **Adaptive TSC Squelch Window:**
   - Reads the current timestamp counter via `__rdtsc()`.
   - Computes `LSN_distance = context_.horizon() - req.missing_lsn`, clamps it to `1ULL << 40` to prevent `uint64_t` shift overflow on stale LSNs, and computes:
     $$\text{adaptive\_squelch} = \text{dynamic\_squelch\_cycles\_} + (\text{clamped\_dist} \ll 8)$$
   - If `now >= last_sent && now - last_sent < adaptive_squelch`, demotes/prefetches `&last_sent` and returns without retransmitting.

3. **Zero-Copy Retransmission & SQPOLL Wakeup:**
   - Looks up `const auto* frame = buffer_.get(req.missing_lsn)`. If `nullptr`, the node has lagged beyond the retransmission window (critical desync) and the call returns.
   - Acquires an SQE via `io_uring_get_sqe(&ring_)` (returns if `nullptr`), prepares `io_uring_prep_send_zc(sqe, client_fd, frame, sizeof(*frame), 0, 0)`, and sets `sqe->buf_index` if `buffer_index_ >= 0`.
   - Updates `last_sent = now` and demotes/prefetches both `&last_sent` and `frame`.
   - Checks `(*ring_.sq.kflags) & IORING_SQ_NEED_WAKEUP` and calls `io_uring_submit(&ring_)` only when SQPOLL requires a wakeup.

4. **Flush Barrier (`sync_barrier`):**
   - Calls `io_uring_submit_and_wait(&ring_, 0)` to ensure pending retransmissions are submitted before buffer modification.

## 4. Public API & Signatures
```cpp
struct nack_request {
    uint64_t missing_lsn;
    uint32_t requester_id;
};

template<typename FrameType, size_t Window>
class nack_handler {
public:
    nack_handler(retransmission_buffer<FrameType, Window>& buf,
                 const slabflux::core::sf_node_ctx& ctx,
                 struct io_uring& ring,
                 int buf_idx = -1);

    void sync_barrier() noexcept;
    void on_nack_received(const nack_request& req, int client_fd);
};
```
- **`nack_handler(buf, ctx, ring, buf_idx)`**: Binds the handler to the retransmission buffer, node context, `io_uring` ring, and optional registered buffer index.
- **`sync_barrier()`**: Submits queued SQEs via `io_uring_submit_and_wait(&ring_, 0)`. Marked `noexcept`.
- **`on_nack_received(req, client_fd)`**: Validates the requested LSN against `context_.horizon()`, applies adaptive TSC squelching, and dispatches a zero-copy retransmission to `client_fd` if the frame is still retained in `buffer_`.

## 5. Internal Dependencies
- [`slabflux/core/sf_node_ctx.hpp`](../../../include/slabflux/core/sf_node_ctx.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
