# Memory Structures ([`memory.hpp`](../../../include/slabflux/core/memory.hpp))

## 1. Architectural Overview
Unmanaged event pointers passed across lock-free conduits require uniform RAII lifecycle hooks without heap-allocated control blocks, and packing 16-bit metadata tags into 64-bit pointers naively via bitmasking (`ptr & 0x0000FFFFFFFFFFFF`) zeroes bits `[63:48]`, corrupting negative high-half canonical x86-64 kernel or `mmap` addresses.

Defined in [`memory.hpp`](../../../include/slabflux/core/memory.hpp) under `slabflux::core`, these two foundational zero-overhead value types address both requirements for lock-free conduit transport and pools. `event_ptr<T>` is an `event_guard<T, null_pool_base>` alias for unmanaged event lifetimes, while `tagged_pointer` is an 8-byte `uint64_t`-backed abstraction that packs a 16-bit metadata tag with a 48-bit virtual address and restores canonical x86-64 sign-extension in `ptr()` via a branchless arithmetic shift. Use `event_ptr<T>` for unmanaged event guards and `tagged_pointer` when transporting tagged addresses through lock-free conduits or pools.

## 2. Data Structures, Memory Layout & Alignment
- **`struct null_pool_base`**:
  - Placeholder pool policy for unmanaged event lifetimes.
  - `static void static_deleter(void*, void*) noexcept {}` (no-op deleter).
- **`template <typename T> using event_ptr = event_guard<T, null_pool_base>`**:
  - Standard smart-pointer alias for unmanaged event lifecycle management.
- **`struct tagged_pointer`**:
  - `uint64_t data{0}` (8 bytes total):
    - Upper 16 bits (`TAG_MASK = 0xFFFF000000000000`): 16-bit metadata tag.
    - Lower 48 bits (`PTR_MASK = 0x0000FFFFFFFFFFFF`): 48-bit virtual address.

## 3. Algorithms, Concurrency & Invariants
- **Packing (`pack`):** Combines a 16-bit `tag` and `ptr` into `data` via `(static_cast<uint64_t>(tag) << 48) | (reinterpret_cast<uint64_t>(ptr) & PTR_MASK)`.
- **Tag Extraction (`tag`):** Shifts `data >> 48` and casts to `uint16_t`.
- **Canonical Address Sign-Extension (`ptr` / `get_address`):**
  - On 64-bit architectures with 48-bit virtual addressing, a naive bitwise AND with `PTR_MASK` clears bits `[63:48]`, corrupting negative (kernel/high-half `mmap`) canonical addresses.
  - `ptr()` enforces canonical sign-extension in O(1) via arithmetic shift: `reinterpret_cast<void*>(static_cast<int64_t>(data << 16) >> 16)`.

## 4. Public API & Signatures
- `struct null_pool_base`:
  - `static void static_deleter(void*, void*) noexcept`
- `template <typename T> using event_ptr = event_guard<T, null_pool_base>`
- `struct tagged_pointer`:
  - `static constexpr uint64_t TAG_MASK = 0xFFFF000000000000`
  - `static constexpr uint64_t PTR_MASK = 0x0000FFFFFFFFFFFF`
  - `SLAB_FORCE_INLINE static tagged_pointer pack(uint16_t tag, void* ptr) noexcept`
  - `SLAB_FORCE_INLINE uint16_t tag() const noexcept`
  - `SLAB_FORCE_INLINE void* ptr() const noexcept`
  - `SLAB_FORCE_INLINE void* get_address() const noexcept`

## 5. Internal Dependencies
- [`slabflux/core/physics.hpp`](../../../include/slabflux/core/physics.hpp)
- [`slabflux/core/conduit.hpp`](../../../include/slabflux/core/conduit.hpp)
- [`slabflux/core/event_guard.hpp`](../../../include/slabflux/core/event_guard.hpp)
- [`slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
