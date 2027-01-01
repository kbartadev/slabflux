# SlabFlux SYS: Offset Pointer ([`slabflux/sys/offset_ptr.hpp`](../../../include/slabflux/sys/offset_ptr.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard C++ raw pointers store absolute virtual addresses, which become invalid whenever a shared-memory region (`mmap`), arena, or memory-mapped snapshot is mapped at a different base virtual address across processes or restarts.
- **What It Is For & Where It Fits:** Encapsulates an 8-byte signed byte displacement relative to `this` (`std::ptrdiff_t offset_`, reserving `0` for `nullptr`), enabling self-relative pointer graphs to relocate across arbitrary virtual base addresses without pointer fixups. Engineers should use it for linked structures inside shared memory or relocatable memory arenas on 64-bit targets.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`offset_ptr<T>` is a self-relative smart pointer for memory-relocatable data structures (such as shared memory or mapped regions at varying virtual base addresses). Instead of storing an absolute virtual address, it stores the signed byte displacement between `this` and the target object.

## 2. Dependencies
- Standard library: `<cstdint>`, `<cstddef>`
- Internal dependencies: None

## 3. Data Structures & Memory Layout

### `slabflux::sys::offset_ptr<T>`
```cpp
template<typename T>
class offset_ptr {
    std::ptrdiff_t offset_;
public:
    offset_ptr();
    explicit offset_ptr(T* ptr);
    inline T* get() const noexcept;
    inline T* operator->() const noexcept;
    inline T& operator*() const noexcept;
    [[nodiscard]] inline std::uintptr_t raw_offset() const noexcept;

    static_assert(sizeof(std::ptrdiff_t) == 8, "offset_ptr requires 64-bit architecture");
};
```
- **Memory Footprint:** 8 bytes (`std::ptrdiff_t offset_`), 8-byte aligned.
- **Architecture Constraint:** Enforced via `static_assert(sizeof(std::ptrdiff_t) == 8, "offset_ptr requires 64-bit architecture")`.

## 4. Public API & Signatures

### Constructors
- `offset_ptr() : offset_(0) {}` — Constructs a null `offset_ptr`.
- `explicit offset_ptr(T* ptr)` — If `ptr == nullptr`, sets `offset_ = 0`; otherwise computes `reinterpret_cast<char*>(ptr) - reinterpret_cast<char*>(this)`.

### Accessors & Operators
- `inline T* get() const noexcept` — Returns `nullptr` if `offset_ == 0`; otherwise returns `reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(this) + offset_)`.
- `inline T* operator->() const noexcept` — Returns `get()`.
- `inline T& operator*() const noexcept` — Returns `*get()`.
- `[[nodiscard]] inline std::uintptr_t raw_offset() const noexcept` — Returns the absolute magnitude of `offset_` as `std::uintptr_t` (`offset_ > 0 ? offset_ : -offset_`).

## 5. Invariants & Constraints
- **Null Sentinel (`offset_ == 0`):** Zero offset is reserved to represent `nullptr`. Consequently, an `offset_ptr<T>` cannot point to its own address (`this`), because `ptr == this` produces `offset_ == 0` and resolves to `nullptr`.
- **Relocation Semantics:** Moving an entire memory region containing both the `offset_ptr` and its target preserves validity without pointer fixups. However, copying or moving an `offset_ptr` object individually (via the defaulted copy/move constructors) copies `offset_` verbatim without rebasing it to the new `this` address.
- **UB-Free Dereference:** Calling `operator*` or `operator->` on a null `offset_ptr` (`offset_ == 0`) dereferences `nullptr` and is undefined behavior.
