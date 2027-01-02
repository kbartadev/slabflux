# SlabFlux Compute: Error Arbiter ([`error_arbiter.hpp`](../../../include/slabflux/rte/error_arbiter.hpp))

## 1. Architectural Overview
Namespace: `slabflux::rte`

Standard C++ error handling—throwing exceptions, calling `std::terminate()`, allocating error strings, or dispatching through `std::function`—causes stack unwinding, allocator jitter, virtual-dispatch overhead, and uncoordinated process termination that discards in-flight diagnostic state.

`slabflux::rte::error_arbiter<Capacity>` is a cache-line-aligned, zero-allocation SPSC ring buffer of 32-byte `error_record` entries (`tsc`, `lsn`, `context`, `code`, `domain`, `severity`) paired with a function-pointer `escalation_fn` policy. Hot-path components (`rte::environment`, `simd_engine`, `temporal_guard`, `causal_backbone`, `spsc_conduit`, `network_conduit`, `management_nanoscope`) report faults without allocating or unwinding via `record_error()`, while a downstream telemetry consumer drains them via `try_pop()`.

- **Execution & Memory Contract:** Zero heap allocation, `noexcept`, fixed compile-time ring `Capacity`, cache-line-isolated producer and consumer states.
- **Concurrency Model:** Single-producer hot-path writer (`record_error`) and single out-of-band telemetry reader (`try_pop`).

## 2. In-Band Fault Recording
When a runtime invariant check (such as `numerical_sanitizer` or `temporal_guard`) fails, it invokes `record_error()`:
- Packs failure metadata (TSC timestamp, LSN, error domain, severity, context, and code) into a fixed-size `error_record`.
- Writes the record into the lock-free ring without unwinding the call stack or allocating memory, enabling downstream forwarding to `sys::audit_ledger` or `sys::blackbox_recorder`.

## 3. Severity-Based Escalation Policy
Fault handling is driven by the configured `escalation_fn` policy according to `error_severity`:
- **WARNING:** Records the event and drops the affected message or SIMD lane; the pipeline continues processing subsequent inputs.
- **CRITICAL:** Transitions the active pipeline into a restricted safe mode (rejecting new inbound risk while preserving orderly handling of open state).
- **PANIC:** Sets the panic state (`has_panicked()`) and invokes escalation (e.g., signaling `failover_orchestrator` to halt outbound heartbeats and hand over to a standby replica).

## 4. Allocation-Free Diagnostic Preservation
Because `record_error()` avoids exception unwinding and immediate process aborts, the ring buffer retains ordered TSC-stamped fault records in memory for external telemetry consumers and post-mortem inspection.

## 5. Public API & Symbols Reference
- `enum class error_severity`
- `enum class error_domain`
- `struct error_record`
- `struct producer_state`
- `struct consumer_state`
- `using escalation_fn`
- `set_escalation_policy()`
- `record_error()`
- `has_panicked()`
- `try_pop()`
