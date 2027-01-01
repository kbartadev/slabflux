# Blueprint: Rank-Aware Allocator

**Header:** [`include/slabflux/core/rank_aware_allocator.hpp`](../../../include/slabflux/core/rank_aware_allocator.hpp)

## 1. Architectural Role
Mitigates physical DRAM bank and rank contention in the memory controller by spacing large buffer allocations across fixed 256 MiB address strides within the pre-allocated HugePage region.

## 2. Core Components & API Quick-Reference
- **External Dependency**:
  - `extern "C" void* get_hugepage_base();` — Supplies the base virtual address of the HugePage backing region.
- **Class `rank_aware_allocator`** (`namespace slabflux::core`):
  - `static void* allocate_isolated_buffer(size_t size)` — Returns `static_cast<char*>(get_hugepage_base()) + current_offset` and advances `current_offset` by `1024 * 1024 * 256` (256 MiB) per call.

## 3. Integration & Constraints
- **Fixed Stride**: Every allocation advances the internal offset by 256 MiB regardless of the requested `size` parameter; callers must ensure the HugePage region is sized to accommodate `256 MiB * num_allocations` plus the final buffer size.
- **Lifecycle & Threading**: Monotonic bump-stride allocator with no `free`/reclamation method. `current_offset` is a non-atomic `static uintptr_t`, so `allocate_isolated_buffer()` must only be called during single-threaded initialization.
- **Header**: [`include/slabflux/core/rank_aware_allocator.hpp`](../../../include/slabflux/core/rank_aware_allocator.hpp)
