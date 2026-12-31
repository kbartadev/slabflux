# SlabFlux Core: Pinned Allocator Isolated (`slabflux/core/pinned_allocator_isolated.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::core`: A strictly deterministic, explicit-lifecycle memory allocator.

- Raw Wait-Free, ABA-Safe Allocation.
- Explicit Lifecycle: In-place construction.
- Raw Wait-Free, ABA-Safe Deallocation.
- Unified Pool Alias.
- Safe ownership collapse for managed handles.

## 2. Declared Symbols
- `class pinned_slab_allocator`
- `struct cell`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/core/managed_data.hpp`
- `slabflux/core/scoped_ptr.hpp`
- `slabflux/platform/os.hpp`
