# Foundation: integrity_guard.hpp

**Header:** [`include/slabflux/core/integrity_guard.hpp`](../../../include/slabflux/core/integrity_guard.hpp)

## Bibliography
1. Serebryany, Dmitri, et al. "AddressSanitizer: A Fast Address Sanity Checker", USENIX ATC, 2012.

## 1. Architectural Overview
Namespace: `slabflux::core`

Slab allocators and raw memory pools reuse fixed-size slots without OS guard pages between allocations, so a buffer underflow, overflow, or use-after-free can silently corrupt adjacent objects. Always-on sanitizers such as ASan add significant runtime and memory overhead that is unacceptable in release HFT builds.

`integrity_guard.hpp` provides lightweight corruption-detection primitives for slab-allocated blocks during bring-up, testing, or integrity audits. `integrity_wrapper<T>` brackets payloads with 64-bit head and tail sentinel canaries (`0xCAFEBABECAFEBABE` / `0xDEADBEEFDEADBEEF`), `verify_canary()` checks sentinel integrity, and `poison_block()` fills freed or uninitialized regions with `0xA5` when `SLAB_DEBUG` is defined (compiling to a no-op in release builds).

## 2. Data Structures, Memory Layout & Alignment

### `template<typename T> struct integrity_wrapper`
Wraps a payload `T` with leading and trailing 64-bit guard words:
- `uint64_t head_canary;` — documented magic value: `0xCAFEBABECAFEBABE`.
- `T payload;` — user payload of type `T`.
- `uint64_t tail_canary;` — documented magic value: `0xDEADBEEFDEADBEEF`.

No explicit `alignas` specifier is applied; alignment follows `std::max(alignof(uint64_t), alignof(T))`.

## 3. Algorithms, Concurrency & Invariants
- **Boundary Canaries**: `head_canary` and `tail_canary` bracket `payload` so buffer underflows or overflows overwrite the 64-bit sentinels, which can be checked via `verify_canary(const uint64_t* canary, uint64_t expected)`.
- **Debug-Only Poisoning**: `poison_block(void* ptr, size_t size)` fills `[ptr, ptr + size)` with `0xA5` via `std::memset(ptr, 0xA5, size)` only when `SLAB_DEBUG` is defined. In non-debug builds, `poison_block` compiles to a no-op so release hot paths incur zero overhead.
- **Pointer Precondition**: `verify_canary` dereferences `canary` directly (`*canary == expected`); callers must ensure `canary` is non-null and suitably aligned.

## 4. Public API & Signatures
- `template<typename T> struct integrity_wrapper`
- `inline void poison_block(void* ptr, size_t size) noexcept` — fills `size` bytes at `ptr` with `0xA5` when `SLAB_DEBUG` is defined.
- `inline bool verify_canary(const uint64_t* canary, uint64_t expected) noexcept` — returns `*canary == expected`.
