# SlabFlux Net: RSS Orchestrator ([`slabflux/net/rss_orchestrator.hpp`](../../../include/slabflux/net/rss_orchestrator.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Kernel-scheduled sockets or shared multi-threaded RX queues force cross-core synchronization, lock contention, and cache-line bouncing when packets from the same TCP flow are processed on different CPU cores. In addition, standard thread-join shutdowns cannot reliably reclaim a tight user-space polling loop if a worker core hangs.
- **What It Is For & Where It Fits:** Configures DPDK NIC Receive Side Scaling (RSS) with TCP 4-Tuple hashing (`RTE_ETH_RSS_NONFRAG_IPV4_TCP | RTE_ETH_RSS_IPV4`) and pins each `matrix_nexus<Gateway, EgressConduit>` event loop to a dedicated DPDK worker lcore. Use it at startup (`configure_hardware_rss` and `ignite`) for lock-free, single-core-per-flow horizontal scaling, and at teardown (`halt`) for graceful shutdown with `SIGUSR1`/`siglongjmp` hung-core recovery.

## 1. Architectural Overview
- **Namespaces:** `slabflux::net` (primary orchestrator) and `slabflux::net::detail` (signal-based hung-core recovery helpers).
- **Role in SlabFlux:** DPDK Receive Side Scaling (RSS) orchestrator for linear horizontal scaling. Configures the physical NIC with TCP 4-Tuple RSS (`RTE_ETH_RSS_NONFRAG_IPV4_TCP | RTE_ETH_RSS_IPV4`) and pins `matrix_nexus<Gateway, EgressConduit>` event loops to isolated DPDK worker lcores.
- **Execution & Concurrency Model:** Enforces mathematical affinity so all packets for a single TCP connection hash to the same RX queue, guaranteeing lock-free, single-core isolation per flow. Each worker runs on a dedicated DPDK lcore launched via `rte_eal_remote_launch`.

## 2. Data Structures, Memory Layout & Alignment
### `namespace slabflux::net::detail`
- `inline thread_local sigjmp_buf hung_core_jmp_buf` — Thread-local jump buffer for forceful core reclamation.
- `inline thread_local bool hung_core_jmp_valid = false` — Guards whether `siglongjmp` is safe to invoke on the current thread.

### `template <typename Gateway, typename EgressConduit> class alignas(core::CACHE_LINE_SIZE) rss_orchestrator`
- **Nested `struct alignas(core::CACHE_LINE_SIZE) worker_context`:**
  - `matrix_nexus<Gateway, EgressConduit>* nexus{nullptr}` — Pointer to the worker's pinned nexus instance.
  - `volatile bool running{true}` — Control flag polled by the worker loop; cache-line aligned to prevent false sharing across L1 caches when `halt()` clears it.
  - `uint32_t lcore_id{RTE_MAX_LCORE}` — Assigned DPDK lcore ID.
  - `pthread_t thread_id{0}` — POSIX thread handle captured by `launch_worker` for `pthread_kill(..., SIGUSR1)`.
- **Members:**
  - `std::vector<worker_context> workers_` — Per-worker context table.
  - `uint16_t port_id_` — DPDK Ethernet port ID.

## 3. Algorithms, Concurrency & Invariants
- **Hardware RSS Configuration (`configure_hardware_rss`):**
  - Sets `rxmode.mq_mode = RTE_ETH_MQ_RX_RSS`, `rss_hf = RTE_ETH_RSS_NONFRAG_IPV4_TCP | RTE_ETH_RSS_IPV4`, and `txmode.mq_mode = RTE_ETH_MQ_TX_NONE`.
  - Calls `rte_eth_dev_configure(port_id, num_queues, num_queues, &port_conf)` and `rte_eth_dev_adjust_nb_rx_tx_desc` starting from `1024` RX/TX descriptors.
  - Sets up all `num_queues` RX and TX queues on `rte_eth_dev_socket_id(port_id)`, starts the device (`rte_eth_dev_start`), and enables promiscuous mode (`rte_eth_promiscuous_enable`). Throws `std::runtime_error` on any DPDK setup failure.
- **Worker Launch (`ignite` / `launch_worker`):**
  - Iterates available secondary lcores via `rte_get_next_lcore(..., 1, 0)`; throws `std::runtime_error` if `lcore_id == RTE_MAX_LCORE`.
  - Inside `launch_worker`: sets `core::thread_context::worker_id = rte_lcore_id()`, installs `detail::handle_core_hang_signal` for `SIGUSR1`, explicitly unblocks `SIGUSR1` via `pthread_sigmask(SIG_UNBLOCK, ...)`, and enters `while (ctx->running) { ctx->nexus->poll_and_execute(); }` inside a `sigsetjmp` guard.
- **Graceful & Forced Shutdown (`halt`):**
  - Sets `w.running = false` on all workers, then spins polling `rte_eal_get_lcore_state(w.lcore_id) == RUNNING` with `rte_pause()`.
  - If `rte_rdtsc() - start_tsc > timeout_tsc` (computed from `rte_get_timer_hz() / 1000 * timeout_ms`), issues `pthread_kill(w.thread_id, SIGUSR1)` followed by `rte_delay_ms(50)` to unwind the hung core via `siglongjmp`.

## 4. Public API & Signatures
- `inline void detail::handle_core_hang_signal(int)` — Signal handler that invokes `siglongjmp(hung_core_jmp_buf, 1)` when `hung_core_jmp_valid` is true.
- `rss_orchestrator(uint16_t port_id)` — Constructs an orchestrator bound to DPDK port `port_id`.
- `static void configure_hardware_rss(uint16_t port_id, uint16_t num_queues, struct rte_mempool* mempool)` — Configures NIC queues, RSS hashing, and promiscuous mode; throws `std::runtime_error` on failure.
- `void ignite(const std::vector<matrix_nexus<Gateway, EgressConduit>*>& nexuses)` — Pins each `matrix_nexus` to a secondary DPDK lcore and launches its polling loop; throws `std::runtime_error` if lcores are insufficient.
- `void print_telemetry() const` — Queries `rte_eth_stats_get` and prints RX/TX packet counts, `imissed`, `ierrors`, and `oerrors` to `std::cout`.
- `uint64_t get_worker_heartbeat(size_t worker_index) const noexcept` — Returns `workers_[worker_index].nexus->get_heartbeat()` if valid, otherwise `0`.
- `void halt(uint32_t timeout_ms = 5000)` — Signals all workers to stop and forcefully reclaims any lcore that exceeds `timeout_ms` via `SIGUSR1`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/net/matrix_nexus.hpp`](../../../include/slabflux/net/matrix_nexus.hpp)
- [`slabflux/core/thread_context.hpp`](../../../include/slabflux/core/thread_context.hpp)
