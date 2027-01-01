# SlabFlux Core: Cartesian Dispatch Pipeline ([`pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp))

## 1. Architectural Overview
Namespace: `slabflux::core`

Runtime event buses and polymorphic handler chains (`std::vector<std::function<...>>` or virtual `Handler*` lists) incur indirect branch mispredictions, heap allocations, and dynamic dependency ordering overhead on every dispatched event.

`pipeline.hpp` is the unified integration header for the SlabFlux compile-time event dispatch subsystem (`slabflux/pipeline/*.hpp`, aggregated into `core.hpp` and used by `net/demux_gateway.hpp`, `compute/physics_reactor.hpp`, and `ai/cognitive_stimulus.hpp`). It contains no implementation logic of its own; instead, it aggregates `hot_path_alignment.hpp` and the seven `slabflux/pipeline/*.hpp` modules—including `dispatch_unroller.hpp`, which defines `template <typename... Handlers> class pipeline`. At compile time, the subsystem resolves handler DAG ordering (evaluating holonomy path ordering over discrete Event DAGs), SFINAE signature matching, context storage, and halt short-circuiting, flattening dispatch into inline machine code with zero virtual function overhead.

## 2. Compile-Time Topological Unrolling
Rather than maintaining dynamic subscriber lists, the pipeline subsystem extracts handler dependencies via Typelist Algebra (`typelist_algebra.hpp`, `ancestor_expansion.hpp`, `inverse_priority.hpp`, `phase_engine.hpp`).
- At compile time, the compiler constructs an ordered execution graph enforcing leaf-first ordering so base contexts are processed sequentially.
- `dispatch_unroller.hpp` flattens the dispatch loop into consecutive inline handler invocations.

## 3. SFINAE Context Probing & Halt Interception
- Handlers do not inherit from virtual interfaces. `signature_router.hpp` probes handler signatures (e.g., `on(Event&, Context&)` vs. `on(Event*)`) and `context_vault.hpp` supplies the requested context storage.
- The unrolled dispatch path monitors halt state (`is_halted(e)`) and short-circuits remaining handlers deterministically when an upstream handler halts or releases ownership.

## 4. Public API & Signatures
`pipeline.hpp` exports no new symbols directly in `slabflux::core`; it re-exports the pipeline subsystem headers (notably `pipeline<Handlers...>` from `dispatch_unroller.hpp`).

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp)
- [`slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp)
- [`slabflux/pipeline/inverse_priority.hpp`](../../../include/slabflux/pipeline/inverse_priority.hpp)
- [`slabflux/pipeline/phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp)
- [`slabflux/pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp)
- [`slabflux/pipeline/signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp)
- [`slabflux/pipeline/dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp)
