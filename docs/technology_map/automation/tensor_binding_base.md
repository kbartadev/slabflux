# SlabFlux Automation: Tensor Binding Base ([`slabflux/automation/tensor_binding_base.hpp`](../../../include/slabflux/automation/tensor_binding_base.hpp))

## 1. Architectural Overview
Namespace: `slabflux::automation` (with internal helper in `slabflux::automation::detail`)

`tensor_binding_base` and the `PhysicalSignal` concept provide compile-time structural identity (`ENGINE_IDENTITY` via a `consteval` FNV-1a hash) and a forced-inline 32-byte AVX alignment predicate (`is_aligned`) for automation nodes registered with the SlabFlux orchestrator. Runtime type checks (`dynamic_cast`, `std::type_info`) to verify component identity and unaligned SIMD loads (which trigger cache-line splits and AVX penalty stalls) both degrade hot-path determinism, while inheriting from an empty marker struct without compile-time identity or alignment checks leaves the orchestrator unable to verify engine compliance or 32-byte AVX alignment before vector execution.

Automation components inherit or inspect `tensor_binding_base` during orchestrator registration and before issuing AVX loads on `PhysicalSignal` buffers, ensuring nodes are recognized as compliant engine components rather than generic wrappers and enforcing 32-byte alignment on `float` signal buffers at compile time and on the hot path.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename T> concept PhysicalSignal`
Enforces SlabFlux-specific hardware accessors for AVX processing:
- `t.physical_signal_ptr()` of exact type `const float*`
- `t.physical_signal_len()` convertible to `size_t`

### `struct tensor_binding_base`
Empty structural base class carrying compile-time identity and alignment helpers:
- `static constexpr uint32_t ENGINE_IDENTITY`: Compile-time FNV-1a hash computed by `detail::tensor_binding_structural_identity()`.

## 3. Algorithms, Concurrency & Invariants
- **Compile-Time Structural Identity (`detail::tensor_binding_structural_identity()`):**
  - Evaluated strictly at compile time (`consteval uint32_t`).
  - Computes a 32-bit FNV-1a hash (offset basis `0x811c9dc5`, prime `0x01000193`) over the string literal `"slabflux::automation::tensor_binding_base"` (including its null terminator).
- **32-Byte AVX Alignment Check (`is_aligned`):**
  - Evaluates `(reinterpret_cast<uintptr_t>(signal.physical_signal_ptr()) & 0x1F) == 0` in a forced-inline, `noexcept` path to prevent unaligned AVX load penalties on the hot path.

## 4. Public API & Signatures
```cpp
namespace slabflux::automation {

template <typename T>
concept PhysicalSignal = requires(T t) {
    { t.physical_signal_ptr() } -> std::same_as<const float*>;
    { t.physical_signal_len() } -> std::convertible_to<size_t>;
};

struct tensor_binding_base {
    static consteval uint32_t get_structural_identity() noexcept;
    static constexpr uint32_t ENGINE_IDENTITY = detail::tensor_binding_structural_identity();

    template <PhysicalSignal S>
    static SLAB_FORCE_INLINE bool is_aligned(const S& signal) noexcept;
};

} // namespace slabflux::automation
```
- `get_structural_identity() noexcept`: Returns the `consteval` FNV-1a structural identity hash.
- `is_aligned(const S& signal) noexcept`: Returns `true` if `signal.physical_signal_ptr()` is 32-byte aligned (`(addr & 0x1F) == 0`).

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
