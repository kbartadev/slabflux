# SlabFlux Automation: Tensor Binding ([`slabflux/automation/tensor_binding.hpp`](../../../include/slabflux/automation/tensor_binding.hpp))

## 1. Architectural Overview
Namespace: `slabflux::automation`

`tensor_binding.hpp` defines the zero-overhead, compile-time tensor contract for passing external or internal tensor types into SlabFlux automation nodes without `std::type_info` overhead or runtime polymorphism. Passing heterogeneous tensor types into compute nodes using C++ virtual interfaces, `std::any`, or `std::type_info` introduces vtable indirection, RTTI overhead, and heap copies when wrapping third-party tensor buffers; on a SIMD hot path, virtual calls prevent inlining and expose raw loops to branch misprediction.

To avoid those costs, `tensor_binding.hpp` pairs a deterministic 1-byte element-type enumeration (`data_type`), a C++20 structural `Tensor` concept, and a non-owning, move-only `tensor_binding<TensorType>` wrapper. Upstream event producers and external tensor adapters satisfy `Tensor` so downstream automation components (such as `tensor_node`) can read `data()`, `numel()`, `shape()`, and `dtype()` inline with zero virtual dispatch. Use `Tensor` to constrain custom tensor event types and `tensor_binding` when passing a non-owning view of a conforming tensor without copying.

## 2. Data Structures, Memory Layout & Alignment

### `enum class data_type : uint8_t`
Deterministic 1-byte representation of tensor element types:
- Floating-point: `FLOAT32`, `FLOAT64`
- Signed integers: `INT8`, `INT16`, `INT32`, `INT64`
- Unsigned integers: `UINT8`, `UINT16`, `UINT32`, `UINT64`
- Other: `BOOL`, `UNKNOWN`

### `template <typename T> concept Tensor`
Requires any conforming tensor type `T` to provide:
- `t.data()` convertible to `const void*`
- `t.numel()` convertible to `size_t`
- `t.dim()` convertible to `size_t`
- `t.shape()` convertible to `std::span<const size_t>`
- `t.dtype()` of exact type `data_type`
- `t.element_size()` convertible to `size_t`

### `template <Tensor TensorType> class tensor_binding`
- **Member:** `TensorType* tensor_ptr_` (non-owning pointer to the bound tensor).
- **Ownership & Lifetime:** Copy construction and copy assignment are deleted to prevent accidental deep copies or ownership confusion. Move construction and move assignment are `noexcept = default`. The caller must ensure the referenced `TensorType` outlives the `tensor_binding`.

## 3. Algorithms, Concurrency & Invariants
- **Zero-Overhead Dispatch:** All member accessors are `const noexcept` inline forwards to `tensor_ptr_`, imposing no virtual table or RTTI cost.
- **Compile-Time Verification:** `TensorType` is constrained by `Tensor<TensorType>`, rejecting non-conforming tensor types at template instantiation time.

## 4. Public API & Signatures
```cpp
namespace slabflux::automation {

enum class data_type : uint8_t {
    FLOAT32, FLOAT64,
    INT8, INT16, INT32, INT64,
    UINT8, UINT16, UINT32, UINT64,
    BOOL, UNKNOWN
};

template <typename T>
concept Tensor = requires(T t) {
    { t.data() } -> std::convertible_to<const void*>;
    { t.numel() } -> std::convertible_to<size_t>;
    { t.dim() } -> std::convertible_to<size_t>;
    { t.shape() } -> std::convertible_to<std::span<const size_t>>;
    { t.dtype() } -> std::same_as<data_type>;
    { t.element_size() } -> std::convertible_to<size_t>;
};

template <Tensor TensorType>
class tensor_binding {
public:
    explicit tensor_binding(TensorType& tensor) noexcept;

    tensor_binding(const tensor_binding&) = delete;
    tensor_binding& operator=(const tensor_binding&) = delete;
    tensor_binding(tensor_binding&&) noexcept = default;
    tensor_binding& operator=(tensor_binding&&) noexcept = default;

    [[nodiscard]] const void* data() const noexcept;
    [[nodiscard]] size_t numel() const noexcept;
    [[nodiscard]] size_t dim() const noexcept;
    [[nodiscard]] std::span<const size_t> shape() const noexcept;
    [[nodiscard]] data_type dtype() const noexcept;
    [[nodiscard]] size_t element_size() const noexcept;
};

} // namespace slabflux::automation
```
