# SlabFlux Core: SPSC Ring Conduit ([`spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp))

## 1. Architectural Overview
Namespace: `slabflux::core`

Even lock-free pointer-passing queues require either a separate pool allocation or an intermediate stack/heap copy when producers construct structured payloads before enqueuing them, adding memory-bandwidth overhead and cache pollution on the hot path.

`slabflux::core::spsc_ring_conduit<T, RequestedCapacity>` is a zero-allocation, lock-free Single-Producer Single-Consumer ring buffer that supports both standard single/batched enqueue-dequeue and two-phase (`reserve` / `commit_push`) in-place construction directly inside the ring's backing storage. It underpins SlabFlux's userspace TCP stack (`virtual_tcp_socket.hpp`, `tcp_flow_engine.hpp`, `tcp_temporal_wheel.hpp`, `public_tcp_gateway.hpp`, `virtual_tcp_listener.hpp`, `virtual_tcp_acceptor.hpp`, `network_conduit_virtual.hpp`), shared-memory ingress/egress (`shm_ingress.hpp`, `shm_egress.hpp`), and security validation (`x509_validator.hpp`).

- **Execution & Memory Contract:** Zero post-init allocation, `noexcept` on all paths; capacity is rounded up at compile time via `std::bit_ceil(RequestedCapacity)` for bitmask indexing (`MASK = Capacity - 1`).
- **Concurrency & Memory Ordering:** Strictly single-producer, single-consumer. Producer and consumer maintain local shadow cursors (`cached_egress_cursor_`, `cached_ingress_cursor_`) refreshed only when locally full/empty, and publish progress via `std::memory_order_release` / `std::memory_order_acquire` on `physical_ingress_gate_` and `physical_egress_gate_`.
- **Cache-Line Isolation:** `ring_`, local cursors, cached cursors, and physical atomic gates are each `alignas(64)` to prevent cross-core false sharing.

## 2. Two-Phase In-Place Commit
- **Reserve Phase (`reserve()` / `reserve_batch_space()`):** Claims one or more ring slots exclusively without advancing the published ingress gate, allowing the producer to construct payloads directly in ring memory. Returns `nullptr` (or `0`) if full.
- **Commit Phase (`commit_push()` / `commit_n(n)`):** Advances `local_ingress_cursor_` and publishes `physical_ingress_gate_` with `std::memory_order_release`.
- **Lookahead & Consumption (`peek()` / `peek_at()` / `consume()` / `consume_n(n)`):** Allows the consumer to inspect committed slots in place before advancing `physical_egress_gate_` with `std::memory_order_release`.

## 3. Public API & Signatures
- `template <typename T, size_t RequestedCapacity> class alignas(64) spsc_ring_conduit`
  - `using ValueType = std::remove_pointer_t<T>`
  - **Producer:** `try_push(const T&) noexcept`, `try_push(ValueType*) noexcept`, `try_push(managed_data<ValueType, Pool>&) noexcept`, `push(...) noexcept`, `push_batch(const T*, size_t) noexcept`, `on_raw_frame(const T&, int) noexcept`
  - **Two-Phase Producer:** `reserve() noexcept`, `reserve_batch_space(size_t) noexcept`, `get_reserved_slot(size_t) noexcept`, `reserve_at(size_t) noexcept`, `commit_push() noexcept`, `commit_n(size_t) noexcept`
  - **Consumer:** `try_pop(T&) noexcept`, `pop() noexcept`, `pop(T&) noexcept`, `try_pop(Pool&) noexcept`, `pop(Pool&) noexcept`, `pop_batch(T*, size_t) noexcept`
  - **Lookahead Consumer:** `is_data_available() noexcept`, `available_to_peek() noexcept`, `peek() noexcept`, `peek_at(size_t) noexcept`, `get_peek_slot(size_t) const noexcept`, `consume() noexcept`, `consume_n(size_t) noexcept`, `commit_pop() noexcept`
  - **Telemetry & Fault Reporting:** `get_ingress_cursor() const noexcept`, `get_egress_cursor() const noexcept`, `occupancy() const noexcept`, `approx_size() const noexcept`, `invalidate_by_ptr(T) noexcept`, `attach_fault_reporter(void*, void (*)(void*, uint32_t)) noexcept`, `on_conduit_full_drop() noexcept`

## 4. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
