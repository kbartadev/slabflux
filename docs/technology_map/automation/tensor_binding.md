# SlabFlux Automation: Tensor Binding (`slabflux/automation/tensor_binding.hpp`)

## 1. Architectural Overview
Defines the compile-time contract for passing external or internal tensor types into SlabFlux automation nodes without `std::type_info` or runtime polymorphism.

## 2. Key Primitives
- **`data_type`**: `uint8_t` enum covering `FLOAT32`, `FLOAT64`, `INT8`–`INT64`, `UINT8`–`UINT64`, `BOOL`, and `UNKNOWN`.
- **`Tensor` concept**: Requires `data()`, `numel()`, `dim()`, `shape()`, `dtype()`, and `element_size()`.
- **`tensor_binding<TensorType>`**: Non-owning, `noexcept`-constructible wrapper holding a `TensorType*` pointer validated at compile time against `Tensor`.
