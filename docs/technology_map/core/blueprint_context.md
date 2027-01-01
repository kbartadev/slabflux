# Blueprint: Ephemeral State & Node Context Architecture

## 1. Architectural Role
Separates per-event pipeline execution state from event payloads and node-wide LSN/socket state. `context.hpp` provides the lightweight ownership-stealing handle passed into pipeline handlers, `pipeline/context_vault.hpp` provides stack-resident heterogeneous context storage, and `sf_node_ctx.hpp` tracks the node's global Log Sequence Number (LSN) horizon and peer routing table.

## 2. Core Components & API Quick-Reference

- **Pipeline Execution Context ([`context.hpp`](../../../include/slabflux/core/context.hpp))**:
  - `struct null_context`: no-op stub with `void* _active_smart_ptr{nullptr}` and `template <typename T> void steal(T&) noexcept`; global instance `inline null_context null_ctx`.
  - `struct context`: holds `void* _active_smart_ptr{nullptr}`, `template <typename E> event_ptr<E> steal(E& current_event) noexcept` (moves the active `event_ptr<E>` out of the pipeline), and `explicit operator bool() const noexcept`.
- **Ephemeral Context Vault ([`pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp))**:
  - Note: [`include/slabflux/core/context_vault.hpp`](../../../include/slabflux/core/context_vault.hpp) is currently empty; the implementation resides in [`include/slabflux/pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp) (included by [`pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)).
  - `REGISTER_CONTEXT(EventType, ...)`: specializes `slabflux::core::context_association<EventType>` with `context_type = typelist<__VA_ARGS__>` and `has_context = true`.
  - `template <typename... Ctxs> struct context_vault`: stores `alignas(64) std::tuple<Ctxs...> storage_`, with `get<Ctx>()`, `get_derived<TargetCtx>()`, and `clear_all()`.
  - `derive_context_list_t<EventDag>` and `get_context_from_vault<EventBase, Ctx>(Vault&)`.
- **Node State & LSN Engine ([`sf_node_ctx.hpp`](../../../include/slabflux/core/sf_node_ctx.hpp))**:
  - `struct alignas(64) sf_node_ctx`:
    - `std::atomic<uint64_t> current_lsn{0}`, `std::atomic<uint64_t> committed_lsn{0}`.
    - `std::array<slabflux::os::socket_t, 256> peer_fds` (initialized to `SLAB_INVALID_SOCKET`).
    - `std::array<int, 256> worker_cores` (initialized to `-1`).
    - Methods: `reserve_next()`, `should_broadcast(uint64_t lsn)` (`(lsn & 0x3F) == 0`), `commit(uint64_t lsn)`, `horizon()`, `get_peer_fd(uint32_t node_id)`, `register_active_worker(uint32_t worker_id, int cpu_id)`.

## 3. Integration & Constraints
- **Memory & Alignment**: `context_vault::storage_` and `sf_node_ctx` are `alignas(64)`.
- **LSN Ordering**: `sf_node_ctx::reserve_next()` uses `std::memory_order_acq_rel`; `commit()` uses `std::memory_order_release` paired with `horizon()`'s `std::memory_order_acquire`.
- **Headers**:
  - [`include/slabflux/core/context.hpp`](../../../include/slabflux/core/context.hpp)
  - [`include/slabflux/core/context_vault.hpp`](../../../include/slabflux/core/context_vault.hpp) (empty) / [`include/slabflux/pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp)
  - [`include/slabflux/core/sf_node_ctx.hpp`](../../../include/slabflux/core/sf_node_ctx.hpp)
