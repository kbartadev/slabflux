# Foundation: server_ingress.hpp

**Header:** [`include/slabflux/net/server_ingress.hpp`](../../../include/slabflux/net/server_ingress.hpp)

## 1. Theoretical & Hardware Foundation
- **Kernel-Bypass Asynchronous Ring I/O (`io_uring`):** Traditional `recvmsg`/`epoll` loops incur repeated user-kernel context switches and per-packet syscall overhead. `io_uring` shares lock-free submission (SQ) and completion (CQ) ring buffers between user space and the kernel. Configuring `IORING_SETUP_SQPOLL` with `IORING_SETUP_SQ_AFF` pins a kernel polling thread (`sq_thread_cpu`) with a 10-second idle window (`sq_thread_idle = 10000`), while `IORING_SETUP_SINGLE_ISSUER`, `IORING_SETUP_COOP_TASKRUN`, and `IORING_SETUP_DEFER_TASKRUN` minimize cross-core synchronization and interrupt overhead.
- **Non-Blocking Completion Polling:** Checking `io_uring_cq_ready` before iterating completions avoids blocking syscalls on the hot path, returning immediately when the CQ ring is empty.
- **Deterministic Ingress Ordering & Timestamping:** Assigning a monotonic Logical Sequence Number (`lsn_gen_.next()`) and capturing the CPU Time Stamp Counter (`__rdtsc()`) at CQE reaping establishes a deterministic total order for downstream event processing without mutexes.
- **Cache-Line Alignment & Branchless Fault Dispatch:** Aligning the ingress engine to 64 bytes (`alignas(64)`) prevents false sharing with adjacent structures. Hardware health checks (`hardware_monitor_.check_health()`) index a 2-entry function pointer table (`aphasic_horizon_[2]`) so fault handling routes out-of-band without conditional branches on the main dispatch path.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/net/server_ingress.hpp`](../../../include/slabflux/net/server_ingress.hpp)
- **Verified Symbols & Invariants:**
  - `slabflux::net::server_ingress` (`alignas(64)`):
    - `server_ingress(int entries, int sq_core_id = -1, int attach_fd = -1, int cq_entries = 0)`: Initializes `struct io_uring ring_` via `io_uring_queue_init_params` with `IORING_SETUP_SINGLE_ISSUER | IORING_SETUP_COOP_TASKRUN | IORING_SETUP_DEFER_TASKRUN`, optional `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF`, optional `IORING_SETUP_ATTACH_WQ`, and optional `IORING_SETUP_CQSIZE`.
    - `poll_clients(auto& bridge)`: Evaluates `hardware_monitor_.check_health()` to select `execute_valid_ingress` or `execute_void_ingress` from `aphasic_horizon_[2]`.
    - `execute_valid_ingress(...)`: Checks `io_uring_cq_ready(&ring)`, iterates CQEs via `io_uring_for_each_cqe`, casts user data to `wire_frame_lsn<char>*`, sets `frame->lsn = lsn_gen.next()` and `frame->ingress_ts = __rdtsc()` when `cqe->res > 0`, invokes `bridge.on_raw_frame(frame, cqe->res)` unconditionally to prevent frame leaks on negative `cqe->res`, and advances the ring via `io_uring_cq_advance(&ring, count)`.
    - `execute_void_ingress(...)`: Calls `ing->tapestry_->engrave_anomaly(fray, lsn_gen.current())` when `tapestry_` is bound.
    - `bind_tapestry(const security::semiotic_tapestry* tapestry)`, `get_ring_fd()`, `get_raw_ring()`, `~server_ingress()`.

## 3. References
1. **Høiland-Jørgensen, T., et al.** (2018). *The eXpress Data Path: Fast Programmable Packet Processing in the OS Kernel*. CoNEXT.
2. **Axboe, J.** (2019). *Efficient IO with io_uring*. Linux Kernel Archives.
