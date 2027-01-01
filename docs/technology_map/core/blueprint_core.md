# Blueprint: core.hpp

**Header:** [`include/slabflux/core.hpp`](../../../include/slabflux/core.hpp)

## 1. Architectural Role
The primary umbrella header for SlabFlux applications. Aggregates core memory pools, lock-free conduits, pipeline dispatch, bridge routers, system hardware shields, network gateways, and runtime environment verification into `namespace slabflux`, and defines the `engine<Logic>` entry point.

## 2. Core Components & API Quick-Reference

- **Aggregated Headers**:
  - Core & Layout: `meta.hpp`, `core/physical_layout.hpp`, `core/hardware_topology.hpp`, `core/pool.hpp`, `core/spsc_conduit.hpp`, `core/mpmc_conduit.hpp`, `core/spsc_ring_conduit.hpp`, `core/conduit.hpp`, `core/pipeline.hpp`, `core/bound_sink.hpp`, `core/runtime_domain.hpp`, `core/event_gateway.hpp`.
  - Bridge, Sys, Net, RTE: `bridge/round_robin_switch.hpp`, `bridge/round_robin_poller.hpp`, `sys/stack_guard.hpp`, `sys/fpu_shield.hpp`, `sys/power_governor.hpp`, `net/demux_gateway.hpp`, `rte/environment.hpp`, `rte/ignition_manifest.hpp`.
- **Re-exported `namespace slabflux` Symbols**:
  - `CACHE_LINE_SIZE`, `pool`, `local_pool`, `spsc_pool`, `mpsc_pool`, `asymmetric_pool`, `mpmc_pool`
  - `conduit` (alias for `core::mpmc_conduit` per `conduit.hpp`), `spsc_ring_conduit`, `spsc_conduit`, `mpmc_conduit`
  - `pipeline`, `bound_sink`, `round_robin_switch`, `round_robin_poller`, `runtime_domain`, `event_gateway`, `demux_gateway`
- **`template <typename Logic> class engine`**:
  - `void ignite()` — Executes `rte::ignition_manifest::verify_all()`, `sys::stack_guard::pre_fault_stack(2048)`, `sys::power_governor::lock_c_states()`, `sys::fpu_shield::engage()`, and `sys::power_governor::warm_up_simd()`.

## 3. Integration & Constraints
- **Ignition Sequence**: `engine::ignite()` pre-faults 2048 bytes of stack, locks CPU C-states, engages the FPU shield, and warms up SIMD units before entering the application loop.
- **Header**: [`include/slabflux/core.hpp`](../../../include/slabflux/core.hpp)
