# SlabFlux Net: Server Ingress ([`slabflux/net/server_ingress.hpp`](../../../include/slabflux/net/server_ingress.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard POSIX `recv()`/`epoll_wait()` ingress loops incur per-call syscall overhead, kernel scheduling jitter, and fragmented timestamping or sequence assignment across layers. Conditional hardware-health checks on the hot path can also introduce branch misprediction penalties.
- **What It Is For & Where It Fits:** Serves as the bare-metal `io_uring` ingress gate for inbound `wire_frame_lsn<char>` frames. It evaluates `sys::mce_listener` health branchlessly via a 2-entry dispatch table (`aphasic_horizon_`), reaps CQEs without blocking (optionally with `IORING_SETUP_SQPOLL`), stamps valid frames with a monotonic `core::sequence_generator` LSN and `__rdtsc()` ingress timestamp, and forwards them to an upstream `Bridge` via `bridge.on_raw_frame`.

## 1. Architectural Overview
- **Namespace:** `slabflux::net`
- **Role in SlabFlux:** Bare-metal Shared Memory (SHM) ingress engine consolidating `io_uring` completion queue reaping with authoritative Logical Sequence Number (LSN) assignment and hardware TSC timestamping (`__rdtsc()`). Acts as the deterministic entry gate for inbound `wire_frame_lsn<char>` frames before forwarding them to an upstream `Bridge`.
- **Execution & Concurrency Model:** Single-issuer, non-blocking event-loop polling (`poll_clients`). Avoids blocking syscalls on the hot path by checking `io_uring_cq_ready(&ring)` before reaping CQEs, optionally offloading submission polling to a pinned kernel `SQPOLL` thread.

## 2. Data Structures, Memory Layout & Alignment
### `class alignas(64) server_ingress`
Cache-line-aligned (`alignas(64)`) to isolate ingress state from adjacent structures:
- `struct io_uring ring_` — Underlying `liburing` ring instance.
- `core::sequence_generator lsn_gen_` — Authoritative monotonic LSN generator.
- `sys::mce_listener hardware_monitor_` — Machine Check Exception (MCE) health monitor polled prior to CQE reaping.
- `bool initialized_ = false` — Tracks whether `io_uring_queue_init_params` succeeded for safe teardown.
- `const security::semiotic_tapestry* tapestry_{ nullptr }` — Optional telemetry/anomaly sink for MCE faults.

## 3. Algorithms, Concurrency & Invariants
- **Ring Initialization (`server_ingress` constructor, Linux):**
  - Always sets `IORING_SETUP_SINGLE_ISSUER | IORING_SETUP_COOP_TASKRUN | IORING_SETUP_DEFER_TASKRUN`.
  - If `sq_core_id >= 0`, enables `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` with `sq_thread_cpu = sq_core_id` and `sq_thread_idle = 10000` (10 seconds) to prevent wakeup syscall jitter during bursty NACK traffic.
  - If `attach_fd >= 0`, sets `IORING_SETUP_ATTACH_WQ` with `wq_fd = attach_fd` to share the `io-wq` pool.
  - If `cq_entries > 0`, sets `IORING_SETUP_CQSIZE` with `cq_entries`.
  - Throws `std::runtime_error` if `io_uring_queue_init_params` returns `< 0`.
- **Branchless Health Dispatch (`poll_clients`):**
  - Defines a 2-entry function pointer table `aphasic_horizon_[2] = { &execute_valid_ingress<BridgeType>, &execute_void_ingress<BridgeType> }`.
  - Evaluates `uint8_t fray = hardware_monitor_.check_health() ? 0 : 1;` and dispatches `aphasic_horizon_[fray](...)`.
- **CQE Reaping (`execute_valid_ingress`):**
  - Returns immediately if `SL_EXPECT_FALSE(!io_uring_cq_ready(&ring))`.
  - Iterates `io_uring_for_each_cqe(&ring, head, cqe)`, extracting `wire_frame_lsn<char>*` via `io_uring_cqe_get_data(cqe)`.
  - When `cqe->res > 0`, assigns `frame->lsn = lsn_gen.next()` and `frame->ingress_ts = __rdtsc()`.
  - Invokes `bridge.on_raw_frame(frame, cqe->res)` unconditionally (even on negative `cqe->res` error codes) so the bridge can release the frame and avoid memory leaks.
  - Advances the CQ by `count` via `io_uring_cq_advance(&ring, count)`.
- **Fault Path (`execute_void_ingress`):**
  - If `tapestry_` is bound, records `ing->tapestry_->engrave_anomaly(fray, lsn_gen.current())`.

## 4. Public API & Signatures
- `server_ingress(int entries, int sq_core_id = -1, int attach_fd = -1, int cq_entries = 0)` — Initializes the `io_uring` instance with the specified queue depth and optional SQPOLL core, shared WQ fd, and CQ size; throws `std::runtime_error` on failure.
- `~server_ingress()` — Calls `io_uring_queue_exit(&ring_)` if `initialized_` is true.
- `void bind_tapestry(const security::semiotic_tapestry* tapestry) noexcept` — Binds an anomaly recording tapestry.
- `int get_ring_fd() const noexcept` — Returns `ring_.ring_fd`.
- `struct io_uring& get_raw_ring() noexcept` — Returns a mutable reference to `ring_`.
- `void poll_clients(auto& bridge)` — Non-blocking poll of the completion queue; dispatches reaped frames to `bridge.on_raw_frame(frame, cqe->res)`.

## 5. Internal Dependencies
- [`slabflux/net/wire_frame_lsn.hpp`](../../../include/slabflux/net/wire_frame_lsn.hpp) (included as `"wire_frame_lsn.hpp"`)
- [`slabflux/core/sequence_generator.hpp`](../../../include/slabflux/core/sequence_generator.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/sys/mce_listener.hpp`](../../../include/slabflux/sys/mce_listener.hpp)
- [`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
