# SlabFlux Sys: Sovereign Thread ([`slabflux/sys/sovereign_thread.hpp`](../../../include/slabflux/sys/sovereign_thread.hpp))

## 1. Architectural Overview
Namespace: `slabflux::sys`

A standard `std::thread` or `pthread` starts with unpinned OS scheduling, unmasked asynchronous signals, unverified CPU ISA features, and unconditioned FPU/vector-unit state. Manually sequencing these OS and hardware-isolation steps in every worker entry point is error-prone and risks partial setup or leaked RAII state.

`sovereign_thread` is the Sovereign Thread Bootstrapper, an RAII object that automates SlabFlux's hardware-level execution protections at thread ignition so a standard OS thread sheds its OS-scheduled context and becomes a deterministic execution unit. Instantiated once on the stack at the entry of every deterministic worker thread, it coordinates ISA verification via `isa_guard::verify_requirements()`, optional physical core pinning via `core::hardware_topology::pin_thread()`, asynchronous signal masking via `signal_shield::block_all_on_current_thread()`, and FPU/vector-unit conditioning via `fpu_shield` and `power_governor::prime_vector_units()`, with its scoped members governing the lifetime of the thread's execution loop.

## 2. Data Structures, Memory Layout & Alignment

### `class sovereign_thread`
RAII bootstrapper holding scoped hardware-shielding members:

| Member | Type | Description |
| :--- | :--- | :--- |
| `shield_` | `fpu_shield` | RAII FPU state shield (constructed before the constructor body runs). |
| `gov_` | `power_governor` | Power/vector-unit governor used to prime vector execution units. |

No explicit `alignas` specifier is applied to `sovereign_thread`.

## 3. Algorithms, Concurrency & Invariants
The constructor `explicit sovereign_thread(int target_core_id = -1)` executes the following ordered ignition sequence after `shield_` and `gov_` are default-constructed:
1. **ISA Verification**: Calls `isa_guard::verify_requirements()` to validate required CPU/ISA capabilities before any hot-path execution.
2. **Core Pinning**: If `target_core_id >= 0`, calls `core::hardware_topology::pin_thread(target_core_id)` to bind the calling thread to the specified physical core. Passing `-1` (the default) skips pinning.
3. **Signal Isolation**: Calls `signal_shield::block_all_on_current_thread()` to mask standard OS signals on the current thread and prevent signal-handler jitter.
4. **Vector Unit Priming**: Calls `gov_.prime_vector_units()` alongside the active `fpu_shield` (`shield_`) to sanitize FPU state and warm vector execution units.

- **Concurrency & Lifetime**: Intended to be constructed once per deterministic worker thread on its own stack, remaining alive for the lifetime of the thread's execution loop so RAII destructors of `fpu_shield` and `power_governor` govern teardown.
- **Exception Safety**: The constructor is not marked `noexcept`; failures in `isa_guard::verify_requirements()`, `hardware_topology::pin_thread()`, `signal_shield::block_all_on_current_thread()`, or `power_governor::prime_vector_units()` propagate according to those subsystems' contracts.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {

class sovereign_thread {
public:
    explicit sovereign_thread(int target_core_id = -1);
};

} // namespace slabflux::sys
```
- **`explicit sovereign_thread(int target_core_id = -1)`**: Runs the 4-step deterministic thread ignition sequence. If `target_core_id >= 0`, pins the current thread to `target_core_id`.

## 5. Internal Dependencies
- [`slabflux/sys/isa_guard.hpp`](../../../include/slabflux/sys/isa_guard.hpp) — `isa_guard::verify_requirements()`
- [`slabflux/sys/signal_shield.hpp`](../../../include/slabflux/sys/signal_shield.hpp) — `signal_shield::block_all_on_current_thread()`
- [`slabflux/sys/fpu_shield.hpp`](../../../include/slabflux/sys/fpu_shield.hpp) — `fpu_shield` member
- [`slabflux/sys/power_governor.hpp`](../../../include/slabflux/sys/power_governor.hpp) — `power_governor` member and `prime_vector_units()`
- [`slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp) — `core::hardware_topology::pin_thread()`
