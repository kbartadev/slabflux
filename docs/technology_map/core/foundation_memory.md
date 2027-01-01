# Foundation: memory.hpp

**Header:** [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)

## 1. Theoretical & Hardware Foundation

On 64-bit x86-64 architectures with 4-level paging, virtual addresses use a 48-bit canonical form: bits `[47:0]` encode the address, while bits `[63:48]` must replicate bit 47 (sign-extension). User-space addresses have bit 47 clear (`0x0000...`), whereas kernel/high-half addresses have bit 47 set (`0xFFFF...`).

Because the upper 16 bits are redundant under 48-bit canonical addressing, a 64-bit word can pack a 16-bit metadata tag alongside a 48-bit pointer (`tagged_pointer`) without increasing struct size or breaking single-instruction atomic/register transfers. Unpacking via arithmetic right-shift (`static_cast<int64_t>(data << 16) >> 16`) restores canonical sign-extension for any 48-bit address, whereas a simple bitmask (`& 0x0000FFFFFFFFFFFF`) would strip upper bits of negative/high-half addresses.

For deterministic event lifetimes, `event_ptr<T>` aliases `event_guard<T, null_pool_base>` to provide zero-overhead RAII lifetime wrappers when no pool reclamation callback is required.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::core`):**
  - `struct null_pool_base`: Defines `static void static_deleter(void*, void*) noexcept {}`.
  - `template <typename T> using event_ptr = event_guard<T, null_pool_base>;`: Standard RAII smart-pointer alias for unmanaged event lifetimes.
  - `struct tagged_pointer`:
    - `uint64_t data{0}`
    - `static constexpr uint64_t TAG_MASK = 0xFFFF000000000000`
    - `static constexpr uint64_t PTR_MASK = 0x0000FFFFFFFFFFFF`
    - `SLAB_FORCE_INLINE static tagged_pointer pack(uint16_t tag, void* ptr) noexcept`: Packs 16-bit `tag` into bits `[63:48]` and `ptr & PTR_MASK` into bits `[47:0]`.
    - `SLAB_FORCE_INLINE uint16_t tag() const noexcept`: Extracts `static_cast<uint16_t>(data >> 48)`.
    - `SLAB_FORCE_INLINE void* ptr() const noexcept` and `get_address() const noexcept`: Restores canonical 64-bit pointer via `static_cast<int64_t>(data << 16) >> 16`.

## 3. References

1. Stroustrup, Bjarne. "The C++ Programming Language", 4th Edition (Resource Acquisition Is Initialization).
2. Intel Corporation. "Intel® 64 and IA-32 Architectures Software Developer’s Manual".
