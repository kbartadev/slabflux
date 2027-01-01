# SlabFlux Core: Tagged Pointer & Event Pointer

**Header:** [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)  
**Namespace:** `slabflux::core`

## 1. Architectural Overview
`memory.hpp` defines `tagged_pointer`, an 8-byte transport token that packs a 16-bit event or protocol tag and a 48-bit x86-64 virtual address into a single `uint64_t` machine word, alongside `null_pool_base` and the `event_ptr<T>` smart-pointer alias (`event_guard` with `null_pool_base`) for unmanaged lifetimes. Passing heterogeneous event types through lock-free conduits using `std::variant`, `std::any`, or virtual base classes introduces type-erasure overhead, larger ring-buffer footprints, pointer chasing, or `vtable` indirect branches on the hot path.

By fitting both identity and address into one word per slot, `tagged_pointer` serves as the standard transport token across lock-free conduits whenever routing typed events by ID. Upstream I/O and transport producers (`uring_duplex`, `dpdk_duplex`, `rio_duplex`, `shm_duplex`, `tcp_stream_fragmenter`, `fused_network_pipeline`) pack `tagged_pointer` tokens into conduits, and downstream `demuxer` and conduit consumers inspect `tag()` and restore `ptr()` without dynamic allocation, polymorphic wrappers, or dereferencing the payload on the routing path.

## 2. Data Structures & Memory Layout
- **`struct tagged_pointer`** (8 bytes, single `uint64_t data{0}` member):
  - Bits `[63:48]` (`TAG_MASK = 0xFFFF000000000000`): 16-bit user/protocol `tag`.
  - Bits `[47:0]` (`PTR_MASK = 0x0000FFFFFFFFFFFF`): Lower 48 bits of the virtual address.
- **`struct null_pool_base`**: Empty policy struct providing `static void static_deleter(void*, void*) noexcept {}`.
- **`template <typename T> using event_ptr = event_guard<T, null_pool_base>`**: Smart-pointer alias wrapping `event_guard` for unmanaged lifetimes.

## 3. Algorithms & Invariants
- **Bit Packing (`pack`)**: Shifts the 16-bit `tag` left by 48 bits and ORs it with `reinterpret_cast<uint64_t>(ptr) & PTR_MASK`.
- **Canonical Address Extraction (`ptr`, `get_address`)**: On x86-64 with 48-bit virtual addressing, a simple bitwise `AND` with `PTR_MASK` clears bits `[63:48]`, which would corrupt negative (kernel-space or high-half) canonical addresses that require bit 47 to be sign-extended into `[63:48]`. `ptr()` restores canonical form via arithmetic shift:
  `static_cast<int64_t>(data << 16) >> 16`.
- **Tag Extraction (`tag`)**: Returns `static_cast<uint16_t>(data >> 48)`.
- **Invariants**: Assumes 48-bit virtual addresses (standard 4-level paging on x86-64); 5-level paging (57-bit addresses) is incompatible with 16-bit top-byte tagging.

## 4. Public API & Usage
```cpp
namespace slabflux::core {
    struct null_pool_base {
        static void static_deleter(void*, void*) noexcept {}
    };

    template <typename T>
    using event_ptr = event_guard<T, null_pool_base>;

    struct tagged_pointer {
        uint64_t data{0};

        static constexpr uint64_t TAG_MASK = 0xFFFF000000000000;
        static constexpr uint64_t PTR_MASK = 0x0000FFFFFFFFFFFF;

        SLAB_FORCE_INLINE static tagged_pointer pack(uint16_t tag, void* ptr) noexcept;
        SLAB_FORCE_INLINE uint16_t tag() const noexcept;
        SLAB_FORCE_INLINE void* ptr() const noexcept;
        SLAB_FORCE_INLINE void* get_address() const noexcept;
    };
}
```

### Example
```cpp
auto token = slabflux::core::tagged_pointer::pack(event_id, payload_ptr);
uint16_t id = token.tag();
auto* ptr = static_cast<MyEvent*>(token.ptr());
```

## 5. Headers & Related Docs
- Header: [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- Dependencies: [`include/slabflux/core/physics.hpp`](../../../include/slabflux/core/physics.hpp), [`include/slabflux/core/conduit.hpp`](../../../include/slabflux/core/conduit.hpp), [`include/slabflux/core/event_guard.hpp`](../../../include/slabflux/core/event_guard.hpp), [`include/slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
