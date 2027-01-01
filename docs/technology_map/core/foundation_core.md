# Foundation: core.hpp

**Header:** [`include/slabflux/core.hpp`](../../../include/slabflux/core.hpp)

## 1. Theoretical & Hardware Foundation

`core.hpp` serves as the top-level umbrella header and deterministic engine bootstrap for SlabFlux:

- **Deterministic Runtime Conditioning**: Before entering the event loop, `engine<Logic>::ignite()` conditions the hardware and OS environment to eliminate tail-latency spikes:
  1. Verifies physical environment prerequisites (`rte::ignition_manifest::verify_all()`).
  2. Pre-faults stack memory (`sys::stack_guard::pre_fault_stack(2048)`) to avoid demand-paging faults during hot-path execution.
  3. Locks CPU C-states (`sys::power_governor::lock_c_states()`) to prevent deep-sleep wakeup latency.
  4. Engages FPU and warms up SIMD units (`sys::fpu_shield::engage()`, `sys::power_governor::warm_up_simd()`) to avoid lazy state-save or frequency-transition penalties.
- **Unified Namespace Facade**: Re-exports core, bridge, and network primitives into `namespace slabflux` for single-include ergonomics.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core.hpp`](../../../include/slabflux/core.hpp)
- **Verified Symbols in `namespace slabflux`:**
  - Re-exports: `CACHE_LINE_SIZE`, `pool`, `local_pool`, `spsc_pool`, `mpsc_pool`, `asymmetric_pool`, `mpmc_pool`, `conduit` (aliased to `mpmc_conduit` in `conduit.hpp`), `spsc_ring_conduit`, `spsc_conduit`, `mpmc_conduit`, `pipeline`, `bound_sink`, `round_robin_switch`, `round_robin_poller`, `runtime_domain`, `event_gateway`, `demux_gateway`.
  - `slabflux::engine<Logic>`: template class providing `void ignite()`.

## 3. References

1. Stroustrup, Bjarne. "The C++ Programming Language", 4th Edition (Resource Acquisition Is Initialization).
2. Gamma, Erich, et al. "Design Patterns: Elements of Reusable Object-Oriented Software", Addison-Wesley, 1994.
