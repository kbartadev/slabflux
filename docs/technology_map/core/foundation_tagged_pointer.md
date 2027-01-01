# Foundation: tagged_pointer.hpp

## 1. Theoretical & Hardware Foundation

On 64-bit x86-64 architectures with 4-level paging, virtual addresses use a 48-bit canonical address space where bits `[63:48]` must be sign-extended copies of bit 47 (`0x0000...` for user-space addresses, `0xFFFF...` for kernel/negative addresses). Because the upper 16 bits are redundant for canonical addresses, they can be repurposed to pack an inline 16-bit metadata tag alongside a pointer in a single 64-bit machine word (`uint64_t`):

- **Zero-Allocation Token Passing**: A 16-bit event/type ID, connection ID, or buffer ID travels with its payload pointer inside an 8-byte value that fits in a single general-purpose register and transfers atomically through lock-free SPSC/MPMC conduits.
- **Canonical Address Reconstruction**: Simply masking with `0x0000FFFFFFFFFFFF` (`PTR_MASK`) zero-extends bit 47, which corrupts high-half canonical addresses. Restoring canonical form requires an arithmetic right shift of a signed 64-bit integer: `static_cast<int64_t>(data << 16) >> 16`.

## 2. Grounding in Codebase

Note: `tagged_pointer` is defined in [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp) (there is no standalone `tagged_pointer.hpp` header).

- [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp):
  - `slabflux::core::tagged_pointer`:
    - `uint64_t data{0}`: 8-byte packed representation.
    - `TAG_MASK = 0xFFFF000000000000`, `PTR_MASK = 0x0000FFFFFFFFFFFF`.
    - `pack(uint16_t tag, void* ptr)`: Packs `(static_cast<uint64_t>(tag) << 48) | (reinterpret_cast<uint64_t>(ptr) & PTR_MASK)`.
    - `tag()`: Extracts the upper 16-bit tag via `static_cast<uint16_t>(data >> 48)`.
    - `ptr()` / `get_address()`: Reconstructs the canonical 64-bit pointer via `reinterpret_cast<void*>(static_cast<int64_t>(data << 16) >> 16)`.

## 3. References

1. Intel Corporation. "Intel® 64 and IA-32 Architectures Software Developer’s Manual".
