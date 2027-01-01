# SlabFlux WORKFLOW: Saga ([`slabflux/workflow/saga.hpp`](../../../include/slabflux/workflow/saga.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** Multi-step operations that can fail mid-flight require compensating rollbacks for previously completed steps. Standard C++ or enterprise saga implementations typically rely on heap-allocated command objects, `std::function` type erasure, virtual dispatch, or dynamic rollback stacks/registries. On a low-latency hot path, those patterns introduce heap-allocation jitter, vtable indirection, instruction-cache misses, and non-deterministic rollback latency.
- **What It Is For & Where It Fits:** `saga_orchestrator` (and `make_saga`) provides a compile-time, concept-verified (`ReversibleTransition<T, Context>`) reversible transition chain in `slabflux::workflow`. It stores transition steps by value in `std::tuple<Transitions...>` and recursively unrolls forward execution (`apply_step<I>`) and reverse compensation (`revert(ctx)`) at compile time against a caller-supplied `Context`. Upstream callers construct a saga inline with `make_saga(ts...)` and invoke `execute(ctx)` whenever a statically known sequence of state mutations requires all-or-nothing semantics with deterministic `O(1)` rollback and zero virtual calls or heap allocations.

## 1. Architectural Overview
Namespace: `slabflux::workflow`

`saga.hpp` implements a compile-time, concept-verified reversible state machine (`saga_orchestrator`). Instead of heap-allocated command objects, virtual dispatch, or dynamic rollback registries, it stores a `std::tuple` of `ReversibleTransition` steps and unrolls forward execution and reverse compensation recursively at compile time.

## 2. Concepts, Data Structures & Memory Layout

### `concept ReversibleTransition`
```cpp
template <typename T, typename Context>
concept ReversibleTransition = requires(T t, Context& ctx) {
    { t.apply(ctx) } -> std::same_as<bool>;
    { t.revert(ctx) } -> std::same_as<void>;
};
```

### `class saga_orchestrator<Context, Transitions...>`
Enforces `static_assert(sizeof...(Transitions) > 0, "Saga must contain at least one hardware transition.")`.

| Member | Visibility | Type | Purpose |
| :--- | :--- | :--- | :--- |
| `transitions_` | `private` | `std::tuple<Transitions...>` | Value-stored sequence of compile-time transition steps |

## 3. Algorithms & Invariants
- **Compile-Time Recursive Forward & Compensation Unwinding (`execute` / `apply_step<I>`)**:
  1. `execute(ctx)` initiates `apply_step<0>(ctx)`.
  2. For each index `I < sizeof...(Transitions)`:
     - Invokes `std::get<I>(transitions_).apply(ctx)` (branch-hinted with `SL_EXPECT_TRUE`).
     - If `apply(ctx)` returns `false`, returns `false` immediately without calling `revert(ctx)` on step `I`; compensation of prior steps `0 .. I-1` is performed during stack unwinding.
     - If `apply(ctx)` returns `true`, recurses to `apply_step<I + 1>(ctx)`.
     - If `apply_step<I + 1>(ctx)` returns `false`, invokes `std::get<I>(transitions_).revert(ctx)` and returns `false`.
  3. Base case `I == sizeof...(Transitions)` returns `true`, indicating all steps succeeded.
- **Zero-Abstraction Guarantee**: All step dispatches are statically resolved via `std::get<I>`, with no virtual calls or dynamic allocations.

## 4. Public API & Signatures
```cpp
namespace slabflux::workflow {

template <typename T, typename Context>
concept ReversibleTransition = requires(T t, Context& ctx) {
    { t.apply(ctx) } -> std::same_as<bool>;
    { t.revert(ctx) } -> std::same_as<void>;
};

template <typename Context, ReversibleTransition<Context>... Transitions>
class saga_orchestrator {
public:
    explicit saga_orchestrator(Transitions... transitions) noexcept;
    SLAB_FORCE_INLINE bool execute(Context& ctx) noexcept;
};

template <typename Context, ReversibleTransition<Context>... Transitions>
static SLAB_FORCE_INLINE auto make_saga(Transitions&&... ts) noexcept;

}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — Provides `SLAB_FORCE_INLINE` and `SL_EXPECT_TRUE`.
