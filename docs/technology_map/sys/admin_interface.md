# SlabFlux Sys: Admin Interface ([`admin_interface.hpp`](../../../include/slabflux/sys/admin_interface.hpp))

## Background & Purpose
- **Why It Exists:** Passing administrative commands between a non-deterministic control plane and a deterministic compute loop using `std::string` messages, JSON/protobuf parsing, or heap-allocated polymorphic command objects introduces dynamic allocation jitter, deserialization overhead, and pointer-chasing stalls on the hot path.
- **What It Is For & Where It Fits:** `admin_interface.hpp` defines the fixed-width, trivially copyable command vocabulary (`admin_cmd_type` and `admin_command`) used by the control plane to issue runtime directives (snapshotting, config reloads, failover, drift-policy updates, health checks). In the SlabFlux runtime (`rte::environment`), `event_arbiter_->poll_next` delivers `sys::admin_command*` events directly to `process_management_plane` for zero-allocation, deterministic dispatch. Use this header when adding or handling control-plane commands that cross into the core compute loop.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`admin_interface.hpp` defines the deterministic command vocabulary and wire payload used by the non-deterministic control plane to issue administrative directives to the SlabFlux Core (such as snapshotting, configuration reloads, failover transitions, drift-policy updates, and health checks).

## 2. Data Structures, Memory Layout & Alignment
- **`enum class admin_cmd_type : uint32_t`**:
  Strongly typed 32-bit command opcode enumeration:
  - `TAKE_SNAPSHOT = 0x01`
  - `RELOAD_CONFIG = 0x02`
  - `FORCE_HALT = 0x03`
  - `ENTER_PASSIVE = 0x04` (High-Availability failover)
  - `RESET_FAULTS = 0x05`
  - `CLEAR_PARKING_LOTS = 0x06`
  - `UPDATE_PRECISION = 0x07`
  - `MANUAL_CHECKPOINT = 0x08`
  - `UPDATE_BASELINE = 0x09`
  - `UPDATE_CRITICAL_DRIFT = 0x0A`
  - `UPDATE_DRIFT_POLICY = 0x0B`
  - `TOGGLE_WEIGHTED_SANITIZATION = 0x0C`
  - `SET_DIVERGENCE_SNAPSHOT_THRESHOLD = 0x0D`
  - `HEALTH_CHECK = 0x0E`
  - `EXPORT_METRICS = 0x0F`
  - `TOGGLE_DRIFT_SMOOTHING = 0x10`
  - `REPLICATE_STATE = 0x11`
- **`struct admin_command`**:
  - `admin_cmd_type type`: 4-byte command opcode.
  - `uint64_t payload`: 8-byte command argument/parameter (16 bytes total with standard 8-byte alignment padding).

## 3. Algorithms, Concurrency & Invariants
- `admin_command` is a trivial, fixed-width value type suitable for lock-free ring transport and deterministic dispatch without heap allocation.
- No functions, threads, or synchronization primitives are defined in this header; transport and LSN stamping are handled by the caller/bus layer.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {

enum class admin_cmd_type : uint32_t {
    TAKE_SNAPSHOT = 0x01,
    RELOAD_CONFIG = 0x02,
    FORCE_HALT    = 0x03,
    ENTER_PASSIVE = 0x04,
    RESET_FAULTS  = 0x05,
    CLEAR_PARKING_LOTS = 0x06,
    UPDATE_PRECISION = 0x07,
    MANUAL_CHECKPOINT = 0x08,
    UPDATE_BASELINE = 0x09,
    UPDATE_CRITICAL_DRIFT = 0x0A,
    UPDATE_DRIFT_POLICY = 0x0B,
    TOGGLE_WEIGHTED_SANITIZATION = 0x0C,
    SET_DIVERGENCE_SNAPSHOT_THRESHOLD = 0x0D,
    HEALTH_CHECK = 0x0E,
    EXPORT_METRICS = 0x0F,
    TOGGLE_DRIFT_SMOOTHING = 0x10,
    REPLICATE_STATE = 0x11
};

struct admin_command {
    admin_cmd_type type;
    uint64_t payload;
};

} // namespace slabflux::sys
```

## 5. Internal Dependencies
None (uses only `<cstdint>`).
