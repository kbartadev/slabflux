# Blueprint: signature_router.hpp

**Header:** [`include/slabflux/pipeline/signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp)

## 1. Architectural Role
Provides compile-time SFINAE trait detection and zero-overhead static dispatch for handler `on(...)` overloads, preserving const-correctness and supporting both context-aware and context-free handler signatures without virtual dispatch.

## 2. Core Components & API Quick-Reference
- **Existence Trait** (`namespace slabflux::core`):
  - `has_on<H>`, `has_on_v<H>` — Detects whether `H::on` exists.
- **Signature Detection Traits** (`<H, E, Ctx>`):
  - Context-aware: `has_on_ref_ctx_void`, `has_on_ref_ctx_bool`, `has_on_cref_ctx_void`, `has_on_cref_ctx_bool` (`on(E&, Ctx&)` / `on(const E&, Ctx&)`).
  - Context-free: `has_on_ptr_void`, `has_on_ptr_bool`, `has_on_cptr_void`, `has_on_cptr_bool`, `has_on_ref_void`, `has_on_ref_bool`, `has_on_cref_void`, `has_on_cref_bool`.
- **Dispatcher**:
  - `template <typename H, typename E, typename EventInstance, typename CtxOpt> SLAB_FORCE_INLINE bool signature_invoke(H& h, EventInstance& ev, CtxOpt ctx_opt) noexcept`
    - Accepts `CtxOpt` as either `Ctx&` or `std::nullptr_t` (context-optional).
    - Projects `ev` as `const E&` when `EventInstance` is `const`, or `E&` otherwise (falling back to `const` overloads if no mutable overload matches).
    - Returns the `bool` result for `bool`-returning overloads (`true` = halt, `false` = continue), or `false` for `void`-returning overloads and unmatched handlers.

## 3. Integration & Constraints
- **Namespace**: Defined in `namespace slabflux::core` despite residing under `include/slabflux/pipeline/`.
- **Const-Correct Projection**: A `const EventInstance` will only bind to `const E&` / `const E*` overloads; if none exist, `signature_invoke` is a no-op returning `false`.
- **Overload Resolution Priority**: When `CtxOpt` is non-null, context-aware overloads are checked before context-free pointer/reference overloads, and mutable overloads before `const` overloads.
- **Header**: [`include/slabflux/pipeline/signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp)
