# SlabFlux Test: Physical Layout Audit ([`physical_layout_test.cpp`](../../../tests/core/physical_layout_test.cpp))

## Background & Purpose
- **Why It Exists (The Problem):** Multi-threaded low-latency engines suffer severe throughput degradation from false sharing when adjacent hot fields share an L1 cache line, and compiler flags or struct changes can silently break alignment, padding, or ABI assumptions without an automated verification gate.
- **What It Is For & Where It Fits:** `PhysicalLayoutTest` ([`tests/core/physical_layout_test.cpp`](../../../tests/core/physical_layout_test.cpp)) audits the physical memory invariants defined in [`slabflux/core/physical_layout.hpp`](../../../include/slabflux/core/physical_layout.hpp)—specifically `CACHE_LINE_SIZE == 64`, `padded_wrapper<T>` 64-byte alignment and size padding, and `numa_allocator` allocation/deallocation sanity. It acts as a regression gate in the test suite for `slabflux::core` memory layout guarantees.

## 1. Architectural Overview
Because SlabFlux relies on hardware cache-line boundaries to eliminate false sharing and stabilize ABI layout across compiler flags, the physical layout audit verifies that the compiler enforces the alignment and padding invariants defined in [`slabflux/core/physical_layout.hpp`](../../../include/slabflux/core/physical_layout.hpp).

## 2. Data Structures & Memory Layout
- **`CACHE_LINE_SIZE`**: `constexpr std::size_t CACHE_LINE_SIZE = 64;` — hardcoded L1 cache-line size in `slabflux::core`.
- **`padded_wrapper<T>`**: `template <typename T> struct alignas(CACHE_LINE_SIZE) padded_wrapper { T data; };` — wraps an arbitrary type `T` so that both `alignof(padded_wrapper<T>)` and `sizeof(padded_wrapper<T>)` are padded to multiples of 64 bytes.
- **`numa_allocator`**: Stateless struct providing `static void* allocate(size_t size, [[maybe_unused]] int node_id)` and `static void deallocate(void* ptr, [[maybe_unused]] size_t size)`. Currently delegates to `::operator new(size)` and `::operator delete(ptr)` as a fallback pending `libnuma` (`numa_alloc_onnode` / `VirtualAllocExNuma`) integration.

## 3. Algorithms & Invariants
The GoogleTest suite `PhysicalLayoutTest` in [`tests/core/physical_layout_test.cpp`](../../../tests/core/physical_layout_test.cpp) verifies three invariants:
1. **`CacheLineInvariants`**: Asserts `CACHE_LINE_SIZE == 64`.
2. **`PaddedWrapperAlignment`**: Wraps a 1-byte `struct small { char c; }` in `padded_wrapper<small>` and asserts `alignof(padded_wrapper<small>) == 64` and `sizeof(padded_wrapper<small>) == 64`.
3. **`NumaAllocatorSanity`**: Executes `numa_allocator::allocate(1024, 0)`, asserts `ptr != nullptr`, and calls `numa_allocator::deallocate(ptr, 1024)`.

## 4. Public API & Usage
- `slabflux::core::CACHE_LINE_SIZE`: Compile-time cache-line constant (`64`).
- `slabflux::core::padded_wrapper<T>`: Cache-line-isolated wrapper for small or hot fields.
- `slabflux::core::numa_allocator::allocate(size, node_id)` / `deallocate(ptr, size)`: Socket-targeted allocation interface.

## 5. Linked Headers & Related Docs
- Headers:
  - [`slabflux/core/physical_layout.hpp`](../../../include/slabflux/core/physical_layout.hpp)
- Tests:
  - [`tests/core/physical_layout_test.cpp`](../../../tests/core/physical_layout_test.cpp)
- Related Docs:
  - [Test Index](test.index.md)
  - [Test Blueprint](blueprint_test.md)
  - [Test Foundation](foundation_test.md)
