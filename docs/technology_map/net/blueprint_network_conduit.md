# Blueprint: network_conduit.hpp

**Header:** [`include/slabflux/net/network_conduit.hpp`](../../../include/slabflux/net/network_conduit.hpp)

## 1. Architectural Role
`network_conduit.hpp` provides the typed, zero-allocation network transport conduit in `slabflux::net`. It defines the `ConduitEvent` concept, cache-line-aligned `wire_frame<T>` framing, `wire_protocol<T>` serialization, and two concrete conduit implementations:
- `network_conduit_socket`: a cross-platform non-blocking socket SPSC ring (`tx_ring_`) with shadow-cached head/tail indices and an `rx_buffer_`.
- `network_conduit_uring` (non-Windows): an `io_uring` (`IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF`) zero-copy conduit with fixed file registration and out-of-order CQE slot tracking.

On non-Windows platforms, `network_conduit<T, Capacity>` aliases `network_conduit_uring<T, Capacity>`; on `_WIN32`, it aliases `network_conduit_socket<T, Capacity>`.

## 2. Core Components & API Quick-Reference
- **Concept**: `template <typename T> concept ConduitEvent`
  - Requires `{ T::TYPE_ID } -> std::convertible_to<uint32_t>` and `std::is_trivially_copyable_v<T>`.
- **Wire Framing & Serialization**:
  - `template <typename T> struct alignas(slabflux::core::CACHE_LINE_SIZE) wire_frame { uint32_t type_id; std::array<std::byte, sizeof(T)> payload; };`
  - `template <typename T> struct wire_protocol`:
    - `static void serialize(wire_frame<T>& frame, const T& ev) noexcept`
    - `static void deserialize(const wire_frame<T>& frame, T& out_ev) noexcept`
- **Class**: `template <ConduitEvent T, size_t Capacity = 1024> class alignas(CACHE_LINE_SIZE) network_conduit_socket`
  - `Capacity` must be a power of 2.
  - `void bind_socket(os_socket_t fd) noexcept`
  - `template <typename SmartPtr> [[nodiscard]] bool push(SmartPtr& ev) noexcept` (raw pointers rejected by `static_assert`)
  - `[[nodiscard]] bool push_ref(const T& ev) noexcept` — serializes into `tx_ring_` using `cached_tx_tail_` and `_mm_prefetch`.
  - `template <typename DomainType> void poll_tx(DomainType&) noexcept` — drains `tx_ring_` via `::send(..., MSG_NOSIGNAL)` with partial-send tracking (`tx_inflight_offset_`).
  - `template <typename DomainType, typename SinkType> void poll_rx(DomainType& local_domain, SinkType& local_sink) noexcept` — reads into `rx_buffer_`, checks `frame->type_id == T::TYPE_ID`, allocates via `local_domain.template make<T>()`, and invokes `local_sink.process(*ev)` or `local_sink.on(*ev)`.
  - `[[nodiscard]] bool is_alive() const noexcept`
- **Class (non-Windows)**: `template <ConduitEvent T, size_t Capacity> class alignas(CACHE_LINE_SIZE) network_conduit_uring`
  - `Capacity` must be a power of 2.
  - `explicit network_conduit_uring(int entries = Capacity)` — initializes `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` (`sq_thread_cpu = 3`).
  - `void bind_socket(int fd) noexcept` — registers `fd` via `io_uring_register_files`.
  - `[[nodiscard]] bool push(T* ev) noexcept` — allocates a slot from `free_indices_`, tags `user_data` with `idx | (1ULL << 63)`, and submits `io_uring_prep_send` with `IOSQE_FIXED_FILE`.
  - `template <typename DomainType> void poll_tx(DomainType& domain) noexcept` — drains TX CQEs and stashes any RX CQEs in `pending_rx_cqes_`.
  - `template <typename DomainType, typename SinkType> void poll_rx(DomainType& domain, SinkType& sink) noexcept` — processes stashed and live RX CQEs, zeroes completed TX buffers via `_mm512_storeu_si512` before `domain.release(...)`, and refills RX SQEs via `io_uring_prep_recv(..., MSG_WAITALL)`.

## 3. Integration & Constraints
- **Power-of-Two Capacity**: Both conduit classes enforce `(Capacity & (Capacity - 1)) == 0`.
- **SIMD & Kernel Constraints**: `network_conduit_uring::poll_rx` uses AVX-512 `_mm512_setzero_si512` / `_mm512_storeu_si512` to sanitize TX buffers before release, and pins the `io_uring` SQPOLL thread to `sq_thread_cpu = 3`.
- **Lifecycle**: On socket error or EOF, `mark_dead()` transitions `is_dead_` atomically and resets partial-transfer state (`network_conduit_socket`) or releases in-flight TX pointers (`network_conduit_uring`).
- **Header**: [`include/slabflux/net/network_conduit.hpp`](../../../include/slabflux/net/network_conduit.hpp)
- **Sibling Docs**: [network_conduit.md](network_conduit.md), [foundation_network_conduit.md](foundation_network_conduit.md)
