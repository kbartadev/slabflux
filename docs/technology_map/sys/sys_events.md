# SlabFlux Sys: Sys Events ([`slabflux/sys/sys_events.hpp`](../../../include/slabflux/sys/sys_events.hpp))

## 1. Architectural Overview
Namespace: `slabflux::sys`

Standard C++ event wrappers (`std::variant`, `std::shared_ptr`, `std::string` reason messages, or polymorphic base classes) introduce heap allocations, reference-counting atomics, vtable indirection, and cache-line fragmentation on control-plane state transitions. In a low-latency messaging engine, passing heavy or pointer-chasing event objects across lock-free queues adds tail-latency jitter during link failover.

`sys_events.hpp` defines compact, 16-byte-aligned, trivially copyable POD notification payloads (`link_dead_event` and `link_ready_event`) for critical network topology state transitions. Upstream transport and link-monitoring code emits these flattened structures with TSC nanosecond timestamps and opaque `uintptr_t` conduit handles, and downstream orchestration—such as `failover_orchestrator` in `slabflux/orchestration/failover_orchestrator.hpp`—consumes them across lock-free event queues to update hot-path routing without dynamic allocation or indirection.

## 2. Data Structures, Memory Layout & Alignment

### `struct alignas(16) link_dead_event`
Flattened network topology failure notification (`alignas(16)`):

| Field | Type | Description |
| :--- | :--- | :--- |
| `node_id` | `uint16_t` | Identifier of the disconnected remote server. |
| `reason_code` | `uint16_t` | Failure classification code (e.g., TCP Reset, Timeout, Heartbeat Failure). |
| `timestamp_ns` | `uint64_t` | TSC-based precise failure timestamp in nanoseconds. |

### `struct alignas(16) link_ready_event`
Connection-established notification indicating a peer conduit is ready for hot-path routing (`alignas(16)`):

| Field | Type | Description |
| :--- | :--- | :--- |
| `node_id` | `uint16_t` | Identifier of the newly connected or recovered remote server. |
| `new_conduit_ptr` | `uintptr_t` | Raw integer pointer to the newly established conduit object. |
| `session_id` | `uint16_t` | Sequence/session identifier used for replay checks. |
| `features_mask` | `uint32_t` | Bitmask of negotiated protocol capabilities (e.g., compression, custom flags). |
| `timestamp_ns` | `uint64_t` | TSC-based precise connection-ready timestamp in nanoseconds. |

## 3. Algorithms, Concurrency & Invariants
- **16-Byte Alignment**: Both event structs are marked `alignas(16)` to support aligned SIMD/128-bit transfers and clean ring-buffer slot placement.
- **Opaque Conduit Passing**: `link_ready_event::new_conduit_ptr` passes the conduit address as a `uintptr_t` rather than a typed pointer, decoupling event transport from the concrete conduit type and keeping the struct trivially copyable.
- **No Internal Synchronization**: These are passive value types; queue ordering and memory visibility are governed by the ring buffer or channel transporting them.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {

struct alignas(16) link_dead_event {
    uint16_t node_id;
    uint16_t reason_code;
    uint64_t timestamp_ns;
};

struct alignas(16) link_ready_event {
    uint16_t node_id;
    uintptr_t new_conduit_ptr;
    uint16_t session_id;
    uint32_t features_mask;
    uint64_t timestamp_ns;
};

} // namespace slabflux::sys
```
