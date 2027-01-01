# SlabFlux RTE: Ignition Manifest ([`ignition_manifest.hpp`](../../../include/slabflux/rte/ignition_manifest.hpp))

## 1. Architectural Overview
Launching a bare-metal deterministic engine on an unverified host—missing required SIMD ISA extensions (e.g., AVX-512, AMX), running under thermal throttling, or spanning misaligned NUMA nodes—causes silent performance degradation, `SIGILL` crashes mid-run, or unpredictable cross-socket latency.

In `slabflux::rte`, `ignition_manifest` serves as the centralized startup pre-flight gatekeeper that aggregates physical and logical hardware guards into a single validation entry point before the deterministic core enters its hot-path polling loop. Invoked synchronously once during single-threaded initialization by `core.hpp` and `sovereign_core.hpp` via `ignition_manifest::verify_all()`, this stateless utility struct delegates sequentially to `sys::isa_guard::verify_requirements()`, `sys::thermal_guard::check_safety()`, and `sys::topology_enforcer::verify_numa()`, emitting `[SYSTEM]` diagnostic status lines to `std::cout` before and after running the checks. Use it once during single-threaded system startup prior to launching deterministic worker threads or igniting any execution environment.

## 2. Data Structures, Memory Layout & Alignment

### `struct ignition_manifest`
- Stateless `struct` containing only `static void verify_all()`.
- No member fields, alignment specifiers, or `static_assert` constraints are declared.

## 3. Algorithms, Concurrency & Invariants
`ignition_manifest::verify_all()` executes the following validation sequence:
1. Logs `[SYSTEM] Initiating Pre-flight...` to `std::cout`.
2. **ISA Verification:** Calls `sys::isa_guard::verify_requirements()` to verify required CPU instruction set extensions (e.g., AVX-512, AMX).
3. **Thermal Safety:** Calls `sys::thermal_guard::check_safety()` to verify CPU die temperature is within safe operating limits.
4. **NUMA Topology:** Calls `sys::topology_enforcer::verify_numa()` to verify memory affinity and NUMA layout.
5. *(Planned/Noted in source comments)*: Verification of locked CPU frequency (via `/proc/cpuinfo` or MSR) and active IRQ shielding are noted as future/commented checks.
6. Logs `[SYSTEM] Everything satisfied. Ignition authorized.` to `std::cout`.

- **Error Handling:** `verify_all()` is not `noexcept`; any guard failure is expected to be handled (e.g., aborted or thrown) by the underlying `sys::*` guard methods before returning authorization.

## 4. Public API & Signatures

### `struct ignition_manifest`
- `static void verify_all()` — Executes the full pre-flight hardware and topology verification sequence and logs authorization status to `std::cout`.

## 5. Internal Dependencies
- [`slabflux/sys/isa_guard.hpp`](../../../include/slabflux/sys/isa_guard.hpp)
- [`slabflux/sys/thermal_guard.hpp`](../../../include/slabflux/sys/thermal_guard.hpp)
- [`slabflux/sys/topology_enforcer.hpp`](../../../include/slabflux/sys/topology_enforcer.hpp)
