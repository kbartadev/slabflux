# Foundation: network_conduit.hpp

**Header:** [`include/slabflux/net/network_conduit.hpp`](../../../include/slabflux/net/network_conduit.hpp)

## 1. Theoretical & Hardware Foundation

`network_conduit.hpp` provides concept-constrained, zero-allocation network transport over either non-blocking OS sockets (`network_conduit_socket`) or Linux `io_uring` kernel bypass (`network_conduit_uring`).

1. **Compile-Time Wire Framing**: `ConduitEvent<T>` enforces `T::TYPE_ID` (convertible to `uint32_t`) and `std::is_trivially_copyable_v<T>`. `wire_frame<T>` is aligned to `slabflux::core::CACHE_LINE_SIZE`, and `wire_protocol<T>` serializes/deserializes via `std::memcpy`.
2. **Shadow-Cached SPSC Socket Ring (`network_conduit_socket`)**: Uses a power-of-two `tx_ring_` with cache-line-aligned `tx_head_`, `tx_tail_`, and core-local shadow registers (`cached_tx_tail_`, `cached_tx_head_`) so producer and consumer avoid cross-core atomic loads unless the cached bound is reached. Slot writes issue `_mm_prefetch(..., _MM_HINT_T0)` for the next slot and a compiler barrier (`asm volatile("" ::: "memory")`) before `tx_head_.store(..., std::memory_order_release)`. Partial send/receive state (`tx_inflight_offset_`, `rx_cursor_`) is reset atomically in `mark_dead()`.
3. **Zero-Copy `io_uring` Conduit (`network_conduit_uring`)**: Initializes `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` (`sq_thread_cpu = 3`) and registers the socket via `io_uring_register_files` (`IOSQE_FIXED_FILE`). An O(1) `free_indices_` stack tracks `tx_inflight_` slots, `user_data` MSB (`1ULL << 63`) separates TX from RX completions, `pending_rx_cqes_` buffers RX completions encountered during `poll_tx`, and completed TX payloads are zeroed with `_mm512_storeu_si512` (`_mm512_setzero_si512()`) before `domain.release(...)`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/net/network_conduit.hpp`](../../../include/slabflux/net/network_conduit.hpp)
- **Verified Symbols:**
  - `slabflux::net::ConduitEvent<T>` (concept)
  - `slabflux::net::wire_frame<T>`, `slabflux::net::wire_protocol<T>` (`serialize`, `deserialize`)
  - `slabflux::net::network_conduit_socket<T, Capacity = 1024>`: `bind_socket`, `push`, `push_ref`, `poll_tx`, `poll_rx`, `is_alive`
  - `slabflux::net::network_conduit_uring<T, Capacity>` (non-Windows): `bind_socket`, `push`, `poll_tx`, `poll_rx`
  - `slabflux::net::network_conduit<T, Capacity = 1024>`: Alias to `network_conduit_uring` on non-Windows, `network_conduit_socket` on Windows.

## 3. References

1. **Blem, E., et al.** (2011). *Power and Performance Characterization of NUMA Multiprocessors*. IEEE. (Atomic operation cache invalidation impact).
2. **David, T., Guerraoui, R., & Trigonakis, V.** (2013). *Everything You Always Wanted to Know About Synchronization but Were Afraid to Ask*. SOSP.
