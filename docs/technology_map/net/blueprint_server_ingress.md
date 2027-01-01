# Blueprint: server_ingress.hpp

**Header:** [`include/slabflux/net/server_ingress.hpp`](../../../include/slabflux/net/server_ingress.hpp)

## 1. Architectural Role
`server_ingress` is the bare-metal Linux `io_uring` network ingestion engine in `slabflux::net`. It connects kernel-bypass `io_uring` completion queue reaping to downstream frame handlers (`bridge`), stamping each valid completion with a deterministic Logical Sequence Number (`core::sequence_generator`) and an RDTSC timestamp (`__rdtsc()`) without blocking syscalls on the hot path.

## 2. Core Components & API Quick-Reference
- **`class alignas(64) server_ingress`** (`namespace slabflux::net`):
  - **Internal State:**
    - `struct io_uring ring_`
    - `core::sequence_generator lsn_gen_`
    - `sys::mce_listener hardware_monitor_`
    - `bool initialized_ = false`
    - `const security::semiotic_tapestry* tapestry_{ nullptr }`
  - **Construction & Destruction:**
    - `server_ingress(int entries, int sq_core_id = -1, int attach_fd = -1, int cq_entries = 0)`
      - Always enables `IORING_SETUP_SINGLE_ISSUER | IORING_SETUP_COOP_TASKRUN | IORING_SETUP_DEFER_TASKRUN`.
      - `sq_core_id >= 0`: enables `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF`, pins `sq_thread_cpu = sq_core_id`, sets `sq_thread_idle = 10000`.
      - `attach_fd >= 0`: enables `IORING_SETUP_ATTACH_WQ` with `wq_fd = attach_fd` to share an existing `io-wq` pool.
      - `cq_entries > 0`: enables `IORING_SETUP_CQSIZE` with `cq_entries`.
      - Throws `std::runtime_error` if `io_uring_queue_init_params` fails.
    - `~server_ingress()`: calls `io_uring_queue_exit(&ring_)` on Linux when `initialized_` is `true`.
  - **Key Methods:**
    - `void bind_tapestry(const security::semiotic_tapestry* tapestry) noexcept` — Binds an optional `semiotic_tapestry` for hardware fault engraving.
    - `int get_ring_fd() const noexcept` — Returns `ring_.ring_fd` for attaching secondary rings.
    - `struct io_uring& get_raw_ring() noexcept` — Exposes the underlying `io_uring` instance for buffer/ring registration.
    - `void poll_clients(auto& bridge)` — Non-blocking poll of the completion queue:
      - Checks `hardware_monitor_.check_health()` and dispatches branchlessly through `aphasic_horizon_[2]` (`execute_valid_ingress` vs. `execute_void_ingress`).
      - `execute_valid_ingress`: returns immediately if `!io_uring_cq_ready(&ring)`. Iterates CQEs via `io_uring_for_each_cqe`, casts `io_uring_cqe_get_data(cqe)` to `wire_frame_lsn<char>*`, assigns `frame->lsn = lsn_gen.next()` and `frame->ingress_ts = __rdtsc()` when `cqe->res > 0`, invokes `bridge.on_raw_frame(frame, cqe->res)` unconditionally (so negative `cqe->res` frames are still released by `bridge`), and advances the CQ via `io_uring_cq_advance(&ring, count)`.
      - `execute_void_ingress`: if `tapestry_` is bound, calls `tapestry_->engrave_anomaly(fray, lsn_gen.current())`.

## 3. Integration & Constraints
- **Platform:** `io_uring` initialization, teardown, and polling are guarded by `#ifdef __linux__`; on non-Linux targets `poll_clients` is a no-op.
- **Alignment & Hot-Path Invariants:** `server_ingress` is `alignas(64)`. No blocking syscalls occur in `poll_clients`; empty CQ rings return immediately via `io_uring_cq_ready(&ring)`.
- **Ownership Contract:** `bridge.on_raw_frame(frame, cqe->res)` is called even when `cqe->res <= 0` so the bridge can reclaim or release the frame buffer without leaking.
- **Related Files:**
  - Header: [`include/slabflux/net/server_ingress.hpp`](../../../include/slabflux/net/server_ingress.hpp)
  - Sibling & Foundation Docs: [`server_ingress.md`](server_ingress.md), [`foundation_server_ingress.md`](foundation_server_ingress.md), [`blueprint_wire_frame_lsn.md`](blueprint_wire_frame_lsn.md)
