# SlabFlux Core: Offset Pointers ([`offset_ptr.hpp`](../../../include/slabflux/core/offset_ptr.hpp))

## 1. Architectural Overview
Namespace: `slabflux::core`

In multi-process architectures leveraging Inter-Process Communication (IPC) via shared memory (e.g., `/dev/shm`), raw C++ virtual pointers (`T*`) are invalid across process boundaries and across restarts because Address Space Layout Randomization (ASLR) maps the same physical memory segment to different virtual base addresses in each process. Standard pointer-swizzling or serialization copies add CPU overhead and break zero-copy linked structures.

`offset_ptr<T>` provides a zero-overhead relative pointer in `slabflux::core` that replaces absolute virtual addresses with signed 64-bit byte offsets relative to its own `this` address (with `0` reserved for `nullptr`). Because the relative distance between two objects within the same contiguous shared-memory slab is invariant across processes and runs, relocatable linked data structures and snapshots remain bit-identical across runs and machines.

## 2. Data Structures, Memory Layout & Alignment
- **`template<typename T> class offset_ptr`**
  - `int64_t offset_` (private): Signed 64-bit byte offset relative to `reinterpret_cast<int64_t>(this)`.
  - No explicit `alignas` specifier or `static_assert` is declared; the class size is `sizeof(int64_t)` (8 bytes).
  - Note: `offset_` has no default member initializer, so default-constructed instances must be initialized via `set()` before calling `get()`.

## 3. Algorithms, Concurrency & Invariants
- **Serialization (`set`)**: If `raw_ptr == nullptr`, `offset_` is set to `0`. Otherwise, `offset_ = reinterpret_cast<int64_t>(raw_ptr) - reinterpret_cast<int64_t>(this)`.
- **Deserialization (`get`)**: If `offset_ == 0`, returns `nullptr`. Otherwise, reconstructs the virtual address as `reinterpret_cast<T*>(reinterpret_cast<int64_t>(this) + offset_)`.
- **Null Sentinel Invariant**: `offset_ == 0` is reserved exclusively as the `nullptr` representation; consequently, an `offset_ptr<T>` cannot point to its own address (`raw_ptr == this`).
- **Concurrency**: Non-atomic; thread safety must be provided externally when mutated concurrently.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    template<typename T>
    class offset_ptr {
    public:
        inline void set(T* raw_ptr) noexcept;
        inline T* get() const noexcept;
        inline T* operator->() const noexcept;
        inline T& operator*() const noexcept;
    };
}
```
- `set(T* raw_ptr) noexcept`: Stores the relative byte offset from `this` to `raw_ptr` (or `0` if `raw_ptr` is null).
- `get() const noexcept`: Resolves and returns the target `T*`, or `nullptr` if `offset_ == 0`.
- `operator->() const noexcept`: Returns `get()`.
- `operator*() const noexcept`: Returns `*get()`.
