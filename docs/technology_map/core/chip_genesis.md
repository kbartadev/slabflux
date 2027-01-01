# SlabFlux Core: Chip Genesis ([`slabflux/core/chip_genesis.hpp`](../../../include/slabflux/core/chip_genesis.hpp))

## 1. Architectural Overview
Early kernel-bypass node prototypes require explicit process memory pinning (`mlockall`), backpressure gating, and wired ingress loops to avoid OS page-fault jitter and unbounded queue growth, yet keeping a legacy `main()` example compiled unconditionally inside a header-only `include/` tree would cause `main` symbol collisions in downstream binaries and test suites. [`chip_genesis.hpp`](../../../include/slabflux/core/chip_genesis.hpp) resolves this by providing a `@deprecated` legacy standalone `main()` bootstrap snippet under `include/slabflux/core/` whose entire body is guarded by `#if defined(SLABFLUX_ENABLE_LEGACY)`, excluding it from normal header-only compilation unless explicitly enabled while porting older examples. When active, it demonstrates wiring `sf_node_ctx`, `vector_lane_256`, `backpressure_valve`, `chip_telemetry`, `nexus_connector`, `slabflux::core::pool<char>`, and `matrix_nexus` into a single polling loop; new applications should use the current pipeline and runner targets instead.

## 2. Data Structures, Memory Layout & Alignment
This file defines no reusable classes, structs, or enums; it instantiates legacy node components as stack-local variables inside `main()`:
- `sf_node_ctx context`
- `vector_lane_256<64> engine`
- `backpressure_valve valve(1024)` (stalls at 1024 LSN)
- `chip_telemetry telemetry`
- `nexus_connector<market_signal, 1024> bridge(context, engine, "truth.log")`
- `slabflux::core::pool<char> rx_pool(4096)`
- `matrix_nexus<decltype(bridge)> nexus(rx_pool, bridge)`

## 3. Algorithms, Concurrency & Invariants
When `SLABFLUX_ENABLE_LEGACY` is defined, `main()` executes the following sequence:
1. Calls `mlockall(MCL_CURRENT | MCL_FUTURE)` to pin process memory.
2. Constructs the context, 256-bit vector lane engine, backpressure valve, telemetry, `nexus_connector` bridge, and `matrix_nexus` ingress.
3. Logs `"[SLABFLUX] Chip is ONLINE."` to `std::cout`.
4. Enters an infinite genesis loop (`while (true) [[likely]]`):
   - Polls and executes ingress frames via `nexus.poll_and_execute()` when `!valve.is_stalled()` (`[[likely]]`).
   - Updates backpressure state via `valve.update(context.current_lsn, context.committed_lsn)`.
   - Records arrival telemetry via `telemetry.record_arrival(context.committed_lsn)`.

## 4. Public API & Signatures

```cpp
// Guarded by #if defined(SLABFLUX_ENABLE_LEGACY)
int main();
```

## 5. Internal Dependencies
(Included only when `SLABFLUX_ENABLE_LEGACY` is defined:)
- [`slabflux/core/sf_node_ctx.hpp`](../../../include/slabflux/core/sf_node_ctx.hpp)
- [`slabflux/compute/vector_lane_engine.hpp`](../../../include/slabflux/compute/vector_lane_engine.hpp)
- [`slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
- [`slabflux/core/chip_telemetry.hpp`](../../../include/slabflux/core/chip_telemetry.hpp)
- [`slabflux/net/nexus_connector.hpp`](../../../include/slabflux/net/nexus_connector.hpp)
