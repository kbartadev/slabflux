# SlabFlux Core: Reflection & MOC Fallbacks ([`pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp))

## 1. Architectural Overview
Namespace: `slabflux::core`

Compile-time event dispatch requires resolving Event-to-Context associations without runtime RTTI, `std::type_info` lookups, or virtual dispatch overhead. Relying solely on an external Meta-Object Compiler (`slabflux_meta`) creates a rigid build dependency and breaks compilation on unregistered or orphan types, while pure template metaprogramming without a fallback chain produces brittle build errors.

`pipeline.hpp` is the unified integration header for the SlabFlux compile-time dispatch pipeline, aggregating `hot_path_alignment.hpp` and the seven `slabflux/pipeline/*.hpp` modules. Through `safe_context_assoc`, it provides a graceful SFINAE probe hierarchy (`reflection::context_association<T>`, `meta::event_context_map<T>`, and empty `typelist<>` fallback) and C++20 `requires`/SFINAE opt-out when `SLABFLUX_ENABLE_META_COMPILER=OFF`. Engineers include `pipeline.hpp` as the single entry point for event-dispatch metadata integration and pipeline assembly.

## 2. The Safe Context Association Probe
To prevent compilation failures when a type is not registered, the `safe_context_assoc` template in the pipeline subsystem implements an ordered SFINAE probe chain.

### Fallback Hierarchy
The system probes for metadata in the following strict order, degrading gracefully:
1. **MOC Output (`reflection::context_association<T>`)**: Checks if the external Meta Compiler generated a rigorous registry map.
2. **Inline Context Maps (`meta::event_context_map<T>`)**: Falls back to inline testing mappings if the MOC was disabled (`SLABFLUX_SKIP_META_COMPILER`).
3. **Empty Typelist**: If no association is found, it silently resolves to an empty `typelist<>`, indicating an Orphan event or an empty Phase Tag.

## 3. Opt-out SFINAE Duck-Typing
If the project is compiled with `SLABFLUX_ENABLE_META_COMPILER=OFF`, the CMake system automatically generates a dummy macro header. The framework cleanly falls back to pure C++20 `requires` concepts and SFINAE duck-typing. While this increases compile times slightly, it allows rapid iteration and debugging without executing the external AST parser.

## 4. Public API & Signatures
`pipeline.hpp` exports no new symbols directly in `slabflux::core`; it aggregates the pipeline subsystem headers (`typelist_algebra.hpp`, `ancestor_expansion.hpp`, `inverse_priority.hpp`, `phase_engine.hpp`, `context_vault.hpp`, `signature_router.hpp`, `dispatch_unroller.hpp`).

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp)
- [`slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp)
- [`slabflux/pipeline/inverse_priority.hpp`](../../../include/slabflux/pipeline/inverse_priority.hpp)
- [`slabflux/pipeline/phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp)
- [`slabflux/pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp)
- [`slabflux/pipeline/signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp)
- [`slabflux/pipeline/dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp)
