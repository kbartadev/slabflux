# SlabFlux Cluster: Cluster Orchestrator ([`slabflux/cluster/cluster_orchestrator.hpp`](../../../include/slabflux/cluster/cluster_orchestrator.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Mutex-guarded membership tables, heap-allocated node maps, and blocking failover routines introduce lock contention, cache-line false sharing, and unpredictable tail latency during health checks and node recovery.
- **What It Is For & Where It Fits:** `slabflux::cluster::cluster_orchestrator` maintains a cache-line-isolated, Structure-of-Arrays (SoA) 32-node membership and `pulse_gate` matrix, enabling O(1) wait-free pulse ingestion (`on_pulse`) and deterministic failover (`initiate_node_rebirth`) backed by `slabflux::io::durable_journal<cluster_event_marker>`. Use it as the cluster-layer coordinator for node lifecycle transitions (`NodeState`), health heartbeats, and NVMe-backed failure markers.

## 1. Architectural Overview
`slabflux::cluster::cluster_orchestrator` coordinates cluster node lifecycle phases, lock-free/wait-free failover execution, and O(1) health visibility across a fixed 32-node membership matrix backed by `slabflux::io::durable_journal<cluster_event_marker>`.

- **Namespace**: `slabflux::cluster`
- **Execution & Memory Model**: Uses a Structure-of-Arrays (SoA) layout that decouples `pulse_gates_` (`std::array<std::atomic<uint64_t>, 32>`) from `membership_matrix_` (`std::array<pulse_vector, 32>`) to enable contiguous AVX-512 / AVX2 vectorization without gather instructions.
- **Concurrency Model**: Lock-free, wait-free atomic state transitions and pulse updates using `acquire`/`release` memory orderings and cache-line (`alignas(64)`) isolation to prevent false sharing.

## 2. Data Structures, Memory Layout & Alignment

### `NodeState` (`enum class : uint8_t`)
Operational lifecycle phases for the cluster coordination matrix:
- `SANCTIFIED` — Active processing mode.
- `STABILIZING` — Safe failover boundary.
- `TRANSITION` — Handover state.
- `REBIRTH` — Snapshot reconstruction phase.

### Global Atomic State
- `alignas(64) extern std::atomic<NodeState> global_node_state` — Cache-line-aligned global node phase.
- `alignas(64) extern std::atomic<uint32_t> last_fatal_error_code` — Cache-line-aligned last fatal error code exported for asynchronous telemetry threads.

### `pulse_vector` (`alignas(64)`)
Node health record carrying a packed 64-bit versioned Pulse Gate (`[32-bit Generation Epoch | 32-bit Synchronized Pulse]`):
- `alignas(64) std::atomic<uint64_t> pulse_gate{0}`
- `uint32_t node_id`
- `NodeState current_phase`
- `emit_pulse()` — Increments the lower 32-bit sequence counter while preserving the upper 32-bit epoch.

### `cluster_event_marker`
Journal marker frame written on failover:
- `uint32_t event_type` — e.g., `0xDEAD` for failure.
- `uint32_t error_code` — Failure code recorded in the journal.

### `cluster_orchestrator`
- `slabflux::io::durable_journal<cluster_event_marker>& journal_` — Reference to the durable journal used for failover marker persistence.
- `alignas(64) std::array<std::atomic<uint64_t>, 32> pulse_gates_{}` — Contiguous SoA array of 32 pulse gates.
- `alignas(64) std::array<pulse_vector, 32> membership_matrix_` — 32-entry node metadata matrix initialized with `node_id = 0..31` in the constructor.

## 3. Algorithms, Concurrency & Invariants
- **Pulse Emission (`pulse_vector::emit_pulse`)**: Loads `pulse_gate` with `memory_order_relaxed`, extracts `seq` (low 32 bits) and `epoch` (high 32 bits), and stores `(epoch << 32) | (seq + 1)` with `memory_order_release`.
- **Pulse Ingestion (`on_pulse`)**: Guards against out-of-bounds nodes (`if (SL_EXPECT_FALSE(incoming.node_id >= 32)) return;`). Loads `incoming.pulse_gate` with `memory_order_acquire`, then stores the value into both `membership_matrix_[incoming.node_id].pulse_gate` and `pulse_gates_[incoming.node_id]` with `memory_order_release`.
- **Wait-Free Failover (`initiate_node_rebirth`, `SLAB_COLD`)**:
  1. Stores `NodeState::STABILIZING` into `global_node_state` (`memory_order_release`) to prevent instruction reordering.
  2. Stores `failure_code` into `last_fatal_error_code` (`memory_order_release`).
  3. Reserves a slot in `journal_` via `journal_.reserve_slot()`; if non-null (`[[likely]]`), writes `event_type = 0xDEAD` and `error_code = failure_code`, then calls `journal_.commit_slot()`.
  4. Calls `journal_.force_flush()` to trigger immediate NVMe sync by the background flusher.
  5. Stores `NodeState::REBIRTH` into `global_node_state` (`memory_order_release`).
- **Quorum Verification (`verify_quorum_simd`, `SLAB_HOT`)**: Declared interface for O(1) SIMD quorum comparison against `deadline_tsc`; currently a stub returning `0`.

## 4. Public API & Signatures
- `enum class NodeState : uint8_t`
- `struct alignas(64) pulse_vector`
  - `SLAB_FORCE_INLINE void emit_pulse() noexcept`
- `struct cluster_event_marker`
- `class cluster_orchestrator`
  - `explicit cluster_orchestrator(slabflux::io::durable_journal<cluster_event_marker>& j) noexcept`
  - `SLAB_COLD void initiate_node_rebirth(uint32_t failure_code) noexcept`
  - `SLAB_FORCE_INLINE void on_pulse(const pulse_vector& incoming) noexcept`
  - `SLAB_HOT uint32_t verify_quorum_simd(uint64_t deadline_tsc) const noexcept`

## 5. Internal Dependencies
- [`slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp)
