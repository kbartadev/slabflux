# Ordered Diffusion Conduit ([`ordered_diffusion_conduit.hpp`](../../../include/slabflux/core/ordered_diffusion_conduit.hpp))

## 1. Architectural Overview
Namespace: `slabflux::core`

Classic `fetch_add` ticket-based MPMC ring queues suffer from head-of-line blocking: if a producer or consumer thread is preempted after claiming a ticket, all subsequent threads stall waiting for that single slot to complete. Scalar slot-scanning loops also incur branch mispredictions and high per-slot atomic load latency.

`ordered_diffusion_conduit<T, RequestedSize>` in `slabflux::core` is a lock-free, AVX2-swept, strictly ordered Multi-Producer Multi-Consumer (MPMC) ring matrix that replaces ticket-based blocking with lazily updated monotonic cursor hints (`ingress_cursor_`, `egress_cursor_`) and 32-slot parallel AVX2 bitmask sweeps (`_mm256_movemask_epi8`). It integrates with `managed_data` and `Pool` types for zero-copy pointer or value passing when strict FIFO progression and preemption-tolerant head-of-line bypass are both required across multiple producers and consumers.

- **Head-of-Line Bypass**: If one thread stalls while writing or reading slot 0, peer threads immediately detect and claim slot 1 in the same 32-byte SIMD sweep without blocking.
- **Strict FIFO Progression**: Bitmask clipping on the initial 32-slot window prevents threads from claiming slots behind the active cursor wavefront, preserving chronological ordering.

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename T, std::size_t RequestedSize> class alignas(64) ordered_diffusion_conduit`**
  - Type aliases: `value_type = T`, `value_type_pod = std::remove_pointer_t<T>`.
  - Compile-time capacity & constraints:
    - `static constexpr std::size_t Capacity = (RequestedSize < 32) ? 32 : std::bit_ceil(RequestedSize);`
    - `static_assert((Capacity % 32) == 0, "Capacity must be a multiple of 32 for AVX2 alignment.");`
    - `static constexpr std::size_t Mask = Capacity - 1;`
  - Slot state constants (`uint8_t`):
    - `STATE_EMPTY = 0`, `STATE_RESERVED = 1`, `STATE_READY = 2`, `STATE_CLAIMED = 3`.
  - Cache-line-isolated fields:
    - `alignas(64) std::atomic<uint8_t>* meta_{nullptr}`: Contiguous 1-byte-per-slot state array (allocated in a 64-byte-aligned region).
    - `alignas(64) T* data_{nullptr}`: Contiguous payload array immediately following `meta_`.
    - `std::size_t total_bytes_{0}`: Sum of `meta_bytes` and `data_bytes` (each rounded up to a 64-byte multiple).
    - `alignas(64) std::atomic<size_t> ingress_cursor_{0}`: Lazy monotonic producer hint.
    - `alignas(64) std::atomic<size_t> egress_cursor_{0}`: Lazy monotonic consumer hint.
- **Backing Memory Allocation**:
  - On non-Windows platforms, the constructor attempts `mmap` with `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE | MAP_LOCKED | MAP_HUGETLB | MAP_HUGE_2MB`, falling back to without hugepages, and finally to `MAP_PRIVATE | MAP_ANONYMOUS` (throwing `std::bad_alloc` if all fail), then calls `madvise(..., MADV_HUGEPAGE | MADV_DONTDUMP)` and `mlock`.
  - On `_WIN32`, allocates via `VirtualAlloc(..., MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)` (throwing `std::bad_alloc` on failure).
  - Placement-new initializes every `meta_[i]` to `STATE_EMPTY`. Destructor calls `munlock`/`munmap` (or `VirtualFree`). Non-copyable.

## 3. Algorithms, Concurrency & Invariants
- **Monotonic Cursor Advancement (`advance_cursor`)**: Uses a `memory_order_relaxed` CAS loop (`compare_exchange_weak`) advancing `cursor` only while `static_cast<intptr_t>(new_val - current) > 0`.
- **AVX2 Push (`try_push`)**:
  1. Loads `ingress_cursor_` (`memory_order_relaxed`).
  2. Sweeps up to `Capacity` slots in 32-byte aligned chunks (`logical_base = current_logical & ~31ULL`, `physical_base = logical_base & Mask`).
  3. Loads 32 state bytes (`_mm256_load_si256`), compares with `STATE_EMPTY` (`0`) via `_mm256_cmpeq_epi8`, and extracts a 32-bit bitmask via `_mm256_movemask_epi8`.
  4. On the first chunk (`offset == 0`), masks out bits below `current_logical & 31` (`mask &= ~((1ULL << bit_offset) - 1)`).
  5. Iterates over set bits (`__builtin_ctz` / `_BitScanForward`), attempting `compare_exchange_strong(STATE_EMPTY, STATE_RESERVED, std::memory_order_acquire)`.
  6. On success, writes `data_[physical_target] = item`, publishes with `meta_[physical_target].store(STATE_READY, std::memory_order_release)`, and calls `advance_cursor(ingress_cursor_, logical_target + 1)`.
  7. On CAS failure (slot stolen by a peer), clears the lowest set bit (`mask &= (mask - 1)`) and checks the next candidate.
- **AVX2 Pop (`try_pop`)**:
  - Symmetric 32-byte AVX2 sweep against `STATE_READY`.
  - Claims via `compare_exchange_strong(STATE_READY, STATE_CLAIMED, std::memory_order_acquire)`.
  - Extracts `data_[physical_target]` via direct assignment (pointers), `std::move` (move-assignable types), or `std::memcpy` (non-move-assignable types).
  - Releases the slot with `meta_[physical_target].store(STATE_EMPTY, std::memory_order_release)` and advances `egress_cursor_`.
- **Blocking Variants (`push`, `pop`)**: Spin on `try_push` / `try_pop` using `_mm_pause()`.
- **Hardware Occupancy Probe (`occupancy`)**: Sweeps `meta_` in 32-byte AVX2 chunks, OR-ing the `STATE_READY` and `STATE_CLAIMED` masks and summing set bits via `__builtin_popcount` / `__popcnt`.

## 4. Public API & Signatures
- `ordered_diffusion_conduit()` / `~ordered_diffusion_conduit()`
- `ordered_diffusion_conduit(const ordered_diffusion_conduit&) = delete`
- `ordered_diffusion_conduit& operator=(const ordered_diffusion_conduit&) = delete`
- `bool try_push(const T& item) noexcept`
- `template<typename U = T> requires (!std::is_pointer_v<U>) bool try_push(T* item) noexcept`
- `bool push(const T& item) noexcept`
- `bool try_pop(T& out_item) noexcept`
- `T pop() noexcept`
- `[[nodiscard]] size_t occupancy() const noexcept`
- `[[nodiscard]] size_t approx_size() const noexcept` (alias for `occupancy()`)
- `template <typename Pool, typename = std::enable_if_t<!std::is_same_v<Pool, T>>> managed_data<value_type_pod, Pool> try_pop(Pool& pool) noexcept`
- `template <typename Pool> bool try_push(managed_data<value_type_pod, Pool>& item) noexcept` (releases `item` on pointer-typed conduits)

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
