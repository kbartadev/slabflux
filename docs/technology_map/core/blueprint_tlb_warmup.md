# Blueprint: TLB Warmup & Memory Pre-Faulting

**Header:** [`include/slabflux/core/tlb_warmup.hpp`](../../../include/slabflux/core/tlb_warmup.hpp)

## 1. Architectural Role
The TLB warmup utility primes CPU Translation Lookaside Buffer (TLB) entries and L1 data cache lines across pre-allocated 2MB HugePage memory regions prior to hot-path execution, reducing initial page-walk and cache-miss latency spikes.

## 2. Core Components & API Quick-Reference
- **`static inline void prime_tlb(void* base, size_t size) noexcept`** (`namespace slabflux::core`)
  - Iterates over `[base, base + size)` in 2MB (`2 * 1024 * 1024`) strides.
  - At each stride `i`:
    - Issues `_mm_prefetch` (`_MM_HINT_T0`) at offsets `i`, `i + 4096`, and `i + 8192`.
    - Performs a `volatile char sink = *(p + i);` read to force physical address translation and residency without branch stalls.
  - Executes `_mm_mfence()` upon completion.

## 3. Integration & Constraints
- **Read-Only Priming**: `prime_tlb` performs a `volatile` read, not a write; it assumes the backing memory has already been allocated/mapped (e.g., via `hardware_topology::allocate_on_local_node` or `string_matrix_pool::initialize`).
- **ISA**: Requires x86 SSE/prefetch intrinsics (`<immintrin.h>`, `<xmmintrin.h>`).
- **Header**: [`include/slabflux/core/tlb_warmup.hpp`](../../../include/slabflux/core/tlb_warmup.hpp).
