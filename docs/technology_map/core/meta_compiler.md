# SlabFlux Compiler: Meta Compiler (`meta_compiler.cpp`)

Unified integration header: [`pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)

## 1. Architectural Overview
Runtime event dispatchers built on virtual functions (`vtable` indirection), `std::function`, or dynamic handler registration tables introduce indirect branch mispredictions, heap allocations, and cache misses on every dispatched message.

To eliminate this runtime overhead, [`pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp) serves as the unified umbrella integration header in `slabflux::core` for SlabFlux's compile-time dispatcher system. It contains no runtime logic of its own; instead, it performs purely compile-time header aggregation, assembling the eight `slabflux/pipeline/*.hpp` meta-programming and dispatch modules (`typelist_algebra.hpp`, `ancestor_expansion.hpp`, `inverse_priority.hpp`, `phase_engine.hpp`, `context_vault.hpp`, `signature_router.hpp`, and `dispatch_unroller.hpp`, along with `hot_path_alignment.hpp`) into a single include point. The `pipeline` class template (`template <typename... Handlers> class pipeline`) itself is defined in [`slabflux/pipeline/dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp) and re-exported through this header. Include `pipeline.hpp` when instantiating a zero-overhead, statically unrolled handler pipeline rather than including internal `slabflux/pipeline/*` headers individually.

## 2. Data Structures, Memory Layout & Alignment
- No structs, classes, enums, or data members are defined directly in `pipeline.hpp`.
- All pipeline data structures, typelist algebra, phase ordering, context storage, signature routing, and unrolled dispatchers reside in the included `slabflux/pipeline/*.hpp` headers.

## 3. Algorithms, Concurrency & Invariants
- `pipeline.hpp` establishes the canonical inclusion order for the compile-time dispatch subsystem:
  1. Alignment and compiler-hint primitives (`hot_path_alignment.hpp`)
  2. Typelist manipulation (`typelist_algebra.hpp`)
  3. Inheritance/ancestor expansion (`ancestor_expansion.hpp`)
  4. Inverse priority ordering (`inverse_priority.hpp`)
  5. Execution phase engine (`phase_engine.hpp`)
  6. Context storage (`context_vault.hpp`)
  7. Signature-based routing (`signature_router.hpp`)
  8. Unrolled `pipeline<Handlers...>` instantiation (`dispatch_unroller.hpp`)

## 4. Public API & Signatures
- `pipeline.hpp` introduces no new symbols in `slabflux::core`; it forwards the `pipeline<Handlers...>` template and supporting primitives from the included pipeline headers.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp)
- [`slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp)
- [`slabflux/pipeline/inverse_priority.hpp`](../../../include/slabflux/pipeline/inverse_priority.hpp)
- [`slabflux/pipeline/phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp)
- [`slabflux/pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp)
- [`slabflux/pipeline/signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp)
- [`slabflux/pipeline/dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp)
