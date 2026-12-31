# SlabFlux Automation: Tensor Binding Base (`slabflux/automation/tensor_binding_base.hpp`)

## 1. Architectural Overview
Provides structural identity and SIMD alignment validation for automation nodes registered with the SlabFlux orchestrator.

## 2. Key Primitives
- **`PhysicalSignal` concept**: Requires `physical_signal_ptr() -> const float*` and `physical_signal_len() -> size_t`.
- **`tensor_binding_base`**: Computes a compile-time FNV-1a identity hash (`ENGINE_IDENTITY`) via `consteval get_structural_identity()`, and provides `is_aligned(const S& signal)` to verify 32-byte alignment (`& 0x1F == 0`) for AVX ingestion.
