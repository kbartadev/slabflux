# Blueprint: eternal_memory.hpp

**Header:** [`include/slabflux/core/eternal_memory.hpp`](../../../include/slabflux/core/eternal_memory.hpp)

## 1. Architectural Role
`eternal_memory.hpp` provides a minimal physical write-through persistence primitive in `namespace slabflux::core`. It explicitly flushes a caller-supplied memory range out of CPU caches to the persistence domain using x86 cache-line write-back and store-fence intrinsics.

## 2. Core Components & API Quick-Reference
- **`slabflux::core::persist_block(const void* addr, size_t len) noexcept`**:
  - Iterates across `[addr, addr + len)` in 64-byte cache-line increments (`for (size_t i = 0; i < len; i += 64)`).
  - Issues `_mm_clwb(const_cast<char*>(p + i))` for each 64-byte line.
  - Issues `_mm_sfence()` after the loop to enforce store/write-back ordering.

## 3. Integration & Constraints
- **ISA Requirement**: Requires `<immintrin.h>` and x86 `CLWB` / `SFENCE` instruction support (`_mm_clwb`, `_mm_sfence`).
- **Cache-Line Granularity**: Flushes in fixed 64-byte steps starting at `addr`.
- **Header & Sibling Docs**:
  - [`include/slabflux/core/eternal_memory.hpp`](../../../include/slabflux/core/eternal_memory.hpp)
  - Sibling doc: [eternal_memory.md](eternal_memory.md)
