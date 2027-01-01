# SlabFlux Sys: Board Monitor ([`slabflux/sys/board_monitor.hpp`](../../../include/slabflux/sys/board_monitor.hpp))

## Background & Purpose
- **Why It Exists:** Tracking cluster node progress in dynamic associative containers (`std::unordered_map` or `std::map`) introduces heap allocations, hash/tree pointer chasing, and lock contention, while packing per-node counters contiguously without alignment causes false sharing across cores updating different nodes.
- **What It Is For & Where It Fits:** `board_monitor` maintains a fixed-size, cache-line-aligned array (`std::array<node_telemetry, 256>`) to track per-node `last_processed_lsn` and `health_score` and detect nodes whose lag exceeds `max_allowed_lag` (1000 LSNs), incrementing `rebirth_triggered_count_` for snapshot resynchronization. It serves as the cluster lag-auditing component for node health monitoring (`report_lsn`, `evaluate_health`, `total_rebirths`). Use it on deterministic monitoring paths where bounded-node LSN lag must be checked without allocations.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`board_monitor` tracks replication/processing progress across up to `MAX_NODES` (256) cluster nodes and audits per-node lag against a master Log Sequence Number (LSN) horizon. When a node's lag exceeds `max_allowed_lag`, the monitor triggers node rebirth accounting to flag desynchronized nodes for snapshot resynchronization.

To guarantee deterministic, allocation-free execution on hot monitoring paths, all per-node telemetry is stored in a fixed-size, cache-line-aligned `std::array` rather than a dynamic associative container.

## 2. Data Structures, Memory Layout & Alignment
### `struct alignas(64) node_telemetry`
Cache-line-aligned (64-byte) per-node state block preventing false sharing across adjacent node entries:
- `uint64_t last_processed_lsn` — Most recent LSN reported by the node.
- `std::atomic<uint32_t> health_score` — Atomic health metric for the node.

### `class board_monitor`
- `static constexpr size_t MAX_NODES = 256;` — Compile-time upper bound on tracked node IDs (`0..255`).
- `std::array<node_telemetry, MAX_NODES> node_states_{};` — Contiguous, zero-initialized fixed array of 256 cache-line-aligned `node_telemetry` slots.
- `const uint64_t max_allowed_lag = 1000;` — Lag threshold (in LSN units) above which node rebirth is triggered.
- `std::atomic<uint64_t> rebirth_triggered_count_{0};` — Monotonic counter of triggered node rebirths.

## 3. Algorithms, Concurrency & Invariants
### Bounds & Lag Auditing
- **Bounds Guard**: Both `report_lsn` and `evaluate_health` check `if (node_id >= MAX_NODES) [[unlikely]] return;`, silently ignoring out-of-range node IDs without throwing or allocating.
- **Lag Calculation**: `evaluate_health` computes `uint64_t lag = master_lsn - telemetry.last_processed_lsn;`. If `lag > max_allowed_lag` (`[[unlikely]]`), it invokes `initiate_node_rebirth(node_id)`. (Callers must ensure `master_lsn >= last_processed_lsn` to avoid unsigned wraparound.)

### Memory Ordering
- `initiate_node_rebirth(uint32_t node_id)` increments `rebirth_triggered_count_` using `fetch_add(1, std::memory_order_release)`.
- `total_rebirths()` reads `rebirth_triggered_count_` using `load(std::memory_order_acquire)`.
- `last_processed_lsn` is a plain `uint64_t`, assuming single-writer updates per `node_id` or external synchronization with `evaluate_health`.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {
    struct alignas(64) node_telemetry {
        uint64_t last_processed_lsn;
        std::atomic<uint32_t> health_score;
    };

    class board_monitor {
    public:
        void report_lsn(uint32_t node_id, uint64_t lsn) noexcept;
        void evaluate_health(uint32_t node_id, uint64_t master_lsn);
        uint64_t total_rebirths() const noexcept;
    };
}
```
- `report_lsn(uint32_t node_id, uint64_t lsn) noexcept` — Records `lsn` for `node_id` if `node_id < MAX_NODES`.
- `evaluate_health(uint32_t node_id, uint64_t master_lsn)` — Computes lag relative to `master_lsn` and invokes `initiate_node_rebirth` if lag exceeds `max_allowed_lag` (1000).
- `total_rebirths() const noexcept` — Returns the total number of rebirths triggered with acquire semantics.

## 5. Internal Dependencies
- [`slabflux/core/sf_node_ctx.hpp`](../../../include/slabflux/core/sf_node_ctx.hpp)
