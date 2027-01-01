# SlabFlux Core: Physical Layout ([`physical_layout.hpp`](../../../include/slabflux/core/physical_layout.hpp))

## 1. Architectural Overview
Namespace: `slabflux::core`

Without explicit 64-byte alignment and padding, adjacent mutable fields—such as producer and consumer cursors or atomic flags—share a CPU cache line, causing MESI cache-line ping-pong and false sharing across cores. On multi-socket systems, allocating buffers without socket awareness also incurs cross-interconnect memory latency.

The `physical_layout` module defines the foundational physical constants and layout primitives that govern the memory geometry of hot-path data structures, including `CACHE_LINE_SIZE = 64`, `padded_wrapper<T>`, and the `numa_allocator` interface. Used across SlabFlux's core queues and alignment primitives (including `hot_path_alignment.hpp`, `cross_orthogonal_queue.hpp`, `orthogonal_manifold.hpp`, `asymmetric_dispersion_queue.hpp`, and `core.hpp`), `padded_wrapper<T>` should be used whenever independent mutable state must be isolated onto its own cache line.

## 2. Data Structures, Memory Layout & Alignment
- **`CACHE_LINE_SIZE`**:
  - `constexpr std::size_t CACHE_LINE_SIZE = 64;`
  - Hardcoded to 64 bytes (rather than compiler-dependent traits) to guarantee ABI stability across compiler tuning flags and prevent MESI thrashing.
- **`template <typename T> struct alignas(CACHE_LINE_SIZE) padded_wrapper`**:
  - `T data;`
  - Aligns `data` on a 64-byte boundary; the compiler pads the struct size to a multiple of `CACHE_LINE_SIZE` so enclosed fields (such as atomic flags or cursors) do not share a cache line with adjacent mutable data.
- **`struct numa_allocator`**: Stateless allocator utility.

## 3. Algorithms, Concurrency & Invariants
- `numa_allocator::allocate(size_t size, [[maybe_unused]] int node_id)`: Intended to allocate memory on the physical CPU socket (`node_id`) via OS NUMA APIs (`numa_alloc_onnode()` on Linux, `VirtualAllocExNuma()` on Windows). In the current implementation, it falls back to `::operator new(size)` until `libnuma` integration is enabled.
- `numa_allocator::deallocate(void* ptr, [[maybe_unused]] size_t size)`: Releases memory via `::operator delete(ptr)`.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    constexpr std::size_t CACHE_LINE_SIZE = 64;

    template <typename T>
    struct alignas(CACHE_LINE_SIZE) padded_wrapper {
        T data;
    };

    struct numa_allocator {
        static void* allocate(size_t size, [[maybe_unused]] int node_id);
        static void deallocate(void* ptr, [[maybe_unused]] size_t size);
    };
}
```
