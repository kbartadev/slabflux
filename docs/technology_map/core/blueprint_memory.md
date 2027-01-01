# Blueprint: memory.hpp

**Header:** [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)

## 1. Architectural Role
`memory.hpp` provides core zero-overhead memory primitives in `slabflux::core`: `event_ptr<T>` for move-only RAII event lifecycle management and `tagged_pointer` for packing a 16-bit type tag with a 48-bit canonical virtual address into a single 64-bit word.

## 2. Core Components & API Quick-Reference
Defined in namespace `slabflux::core`:

- **`struct null_pool_base`**
  Placeholder pool type with `static void static_deleter(void*, void*) noexcept {}` for unmanaged event lifetimes.
- **`template <typename T> using event_ptr = event_guard<T, null_pool_base>;`**
  Move-only RAII smart pointer (defined in [`event_guard.hpp`](../../../include/slabflux/core/event_guard.hpp)). Copy construction and copy assignment are deleted; supports `release()`, `get()`, `operator*()`, `operator->()`, and `explicit operator bool()`.
- **`struct tagged_pointer`**
  - `uint64_t data{0}`
  - `static constexpr uint64_t TAG_MASK = 0xFFFF000000000000;`
  - `static constexpr uint64_t PTR_MASK = 0x0000FFFFFFFFFFFF;`
  - `SLAB_FORCE_INLINE static tagged_pointer pack(uint16_t tag, void* ptr) noexcept` — Packs `tag` into bits `[63:48]` and `ptr & PTR_MASK` into bits `[47:0]`.
  - `SLAB_FORCE_INLINE uint16_t tag() const noexcept` — Extracts `data >> 48`.
  - `SLAB_FORCE_INLINE void* ptr() const noexcept` — Reconstructs a canonical 64-bit pointer via arithmetic sign-extension (`static_cast<int64_t>(data << 16) >> 16`) so upper-half kernel/mmap addresses are preserved.
  - `SLAB_FORCE_INLINE void* get_address() const noexcept` — Returns `ptr()`.

## 3. Integration & Constraints
- **48-bit virtual address assumption**: `tagged_pointer` relies on x86-64 48-bit canonical addressing (bits `[63:48]` must match bit `47` of the original pointer). Incompatible with 5-level paging (57-bit virtual addresses) if high bits are used.
- **No-op deleter on `event_ptr<T>`**: `event_ptr<T>` uses `null_pool_base::static_deleter`; pool-managed events should use `event_guard<T, Pool>` directly with a real pool deleter.
- **Related headers**:
  - [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
  - [`include/slabflux/core/event_guard.hpp`](../../../include/slabflux/core/event_guard.hpp)
  - [`include/slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
