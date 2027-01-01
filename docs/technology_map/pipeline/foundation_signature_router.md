# Foundation: signature_router.hpp

**Header:** [`include/slabflux/pipeline/signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp)

## 1. Theoretical & Hardware Foundation
A zero-overhead event pipeline must support heterogeneous handler signatures (`void` vs `bool` return, `E&` / `const E&` / `E*` / `const E*` event parameters, with or without `Ctx&`) without forcing handlers to inherit from a virtual interface. `signature_router.hpp` resolves and invokes the exact `H::on(...)` overload at compile time:
- **SFINAE `static_cast` Signature Shielding:** Each trait (`has_on_ref_ctx_void`, `has_on_ref_ctx_bool`, `has_on_cref_ctx_void`, `has_on_cref_ctx_bool`, `has_on_ptr_void`, `has_on_ptr_bool`, `has_on_cptr_void`, `has_on_cptr_bool`, `has_on_ref_void`, `has_on_ref_bool`, `has_on_cref_void`, `has_on_cref_bool`) probes `&std::remove_reference_t<H>::on` via an explicit `static_cast` to the target member-function pointer type inside `std::void_t`. This prevents the compiler from instantiating unconstrained template `on` bodies for non-matching base types.
- **Const-Correct Projection:** `signature_invoke<H, E, EventInstance, CtxOpt>` checks `std::is_const_v<std::remove_reference_t<EventInstance>>`. Const events only match `const E&` / `const E*` overloads; mutable events prefer mutable overloads (`E&`, `E*`) and fall back to `const` overloads when no mutable match exists.
- **Normalized Halt Semantics:** `signature_invoke` is `SLAB_FORCE_INLINE` and returns `bool`. Overloads returning `bool` propagate their return value directly (`true` halts the pipeline), whereas `void` overloads execute and return `false` (continue).

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/pipeline/signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp)
- **Dependencies:** [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) (`SLAB_FORCE_INLINE`).
- **Verified Symbols & Invariants:**
  - `slabflux::core::has_on<H>`, `has_on_v<H>`
  - Context-bound traits: `has_on_ref_ctx_void`, `has_on_ref_ctx_bool`, `has_on_cref_ctx_void`, `has_on_cref_ctx_bool`
  - Context-free traits: `has_on_ptr_void`, `has_on_ptr_bool`, `has_on_cptr_void`, `has_on_cptr_bool`, `has_on_ref_void`, `has_on_ref_bool`, `has_on_cref_void`, `has_on_cref_bool`
  - `slabflux::core::signature_invoke<H, E, EventInstance, CtxOpt>(H& h, EventInstance& ev, CtxOpt ctx_opt) noexcept -> bool`

## 3. References
1. **Vandevoorde, D., & Josuttis, N. M.** (2002). *C++ Templates: The Complete Guide*. (SFINAE - Substitution Failure Is Not An Error mechanics).
2. **Meyers, S.** (2014). *Effective Modern C++*. (Perfect forwarding and universal references).
