# Network Conduit & Gateway ([`network_conduit.hpp`](../../../include/slabflux/core/network_conduit.hpp))

## 1. Architectural Overview
- **Namespace:** `slabflux::core` (aliases `namespace transport = ::slabflux::transport`)
- **Overview & Motivation:** Coupling processing pipelines directly to blocking POSIX `::send` calls stalls hot-path threads on kernel socket-buffer backpressure (`EAGAIN`/`EWOULDBLOCK`), while per-packet heap allocations and naive retry spin-loops waste CPU cycles or drop frames under transient socket saturation. `standard_egress_gateway` provides the standard OS socket egress engine in `slabflux::core`, matching the hot-path swap API of `io_uring`/DPDK gateways. It drains frames from an upstream interconnect conduit (such as `spsc_conduit`), transmits payloads (`raw_tcp_frame` or POD structs) via `::send(..., MSG_NOSIGNAL)`, reclaims sent frames to the upstream `PoolType`, losslessly reverts unsent suffixes via `revert_batch` on `EAGAIN`/`EWOULDBLOCK`, and reports faults to an attached `error_arbiter`.
- **Execution & Memory Model:** Vectorized burst polling (`MaxBurstSize = 32`) on a cache-line-aligned (`alignas(64)`) gateway object with zero-spin backpressure handling and pool reclamation on successful transmission.

## 2. Data Structures, Memory Layout & Alignment
- **Template Parameters:** `template <typename TargetConduit, typename PoolType, std::size_t MaxBurstSize = 32>`
- **`class alignas(64) standard_egress_gateway`**:
  - `int socket_fd_{-1}`
  - `TargetConduit& interconnect_conduit_`
  - `PoolType& mem_pool_`
  - `std::atomic<bool>& running_sentinel_`
  - `alignas(64) std::size_t tx_count_{0}`: Cache-line-isolated transmit counter.
  - `alignas(64) std::size_t drop_count_{0}`: Cache-line-isolated drop counter.
  - `void (*fault_fn_)(void*, uint32_t){nullptr}`: Optional `error_arbiter` fault callback.
  - `void* arbiter_ptr_{nullptr}`: Opaque arbiter context pointer.

## 3. Algorithms, Concurrency & Invariants
- **Vectorized Egress Poll (`poll_egress`, `SLAB_HOT`):**
  1. Allocates a stack-local `alignas(64) typename TargetConduit::value_type batch[MaxBurstSize]`.
  2. Drains up to `MaxBurstSize` items via `interconnect_conduit_.pop_batch(batch, MaxBurstSize)`. Returns immediately if `pulled == 0` (`SL_EXPECT_FALSE`).
  3. For each item `i` in `[0, pulled)`:
     - Extracts `void* addr` (`static_cast<void*>(batch[i])` if `TargetConduit::value_type` is a pointer; otherwise `batch[i].get_address()`).
     - Resolves `FrameType = typename TargetConduit::value_type_pod`.
     - If `static_cast<transport::raw_tcp_frame*>(addr)->data` is valid (`requires` expression), sends `raw->data` with length `raw->payload_length`; otherwise sends `addr` with length `sizeof(FrameType)`.
     - Invokes `::send(socket_fd_, send_buf, send_size, MSG_NOSIGNAL)`.
     - **Success (`res >= 0`):** Reclaims the frame via `mem_pool_.release(reinterpret_cast<FrameType*>(addr))` and increments `tx_count_++`.
     - **Backpressure (`errno == EAGAIN || errno == EWOULDBLOCK`):** Losslessly returns the unsent suffix `(batch + i, pulled - i)` to the conduit via `interconnect_conduit_.revert_batch(batch + i, pulled - i)` and returns immediately without spinning.

## 4. Public API & Signatures
- `template <typename TargetConduit, typename PoolType, std::size_t MaxBurstSize = 32> class alignas(64) standard_egress_gateway`:
  - `explicit standard_egress_gateway(int sock, TargetConduit& conduit, PoolType& pool, std::atomic<bool>& running) noexcept`
  - `~standard_egress_gateway() = default`
  - `void attach_fault_reporter(void* arbiter, void (*fn)(void*, uint32_t)) noexcept` — Attaches an `error_arbiter` fault callback.
  - `SLAB_HOT void poll_egress() noexcept` — Drains a burst of up to `MaxBurstSize` frames from `interconnect_conduit_`, transmits them via `::send`, and reclaims or reverts frames based on socket readiness.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
