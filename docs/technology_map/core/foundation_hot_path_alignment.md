# Foundation: hot_path_alignment.hpp

**Header:** [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)

## 1. Theoretical & Hardware Foundation

Instruction-cache (I-Cache) misses, branch mispredictions, and cold error-handling code interleaved with critical loops degrade deterministic hot-path throughput. Compiler and linker placement controls address these microarchitectural bottlenecks:
- **Code Section Partitioning & Hot/Cold Separation**: Placing hot functions in `.text.hot` (or `.text$hot` on MSVC, and `.text.expert.<name>` with 64-byte alignment) keeps critical machine code contiguous in the I-Cache, while `noinline` + `cold` attributes push error-handling paths out of the hot instruction footprint.
- **Inlining & Branch Hints**: `flatten` + `always_inline` eliminates call overhead on leaf helpers, and `__builtin_expect` guides static branch layout so the fall-through path remains the expected path.
- **Loop Control & Busy-Wait Relaxation**: Disabling vectorization/interleaving while unrolling (`SLAB_FLAT_PATH` on Clang) preserves deterministic scalar instruction scheduling, and `_mm_pause()` relaxes the CPU pipeline during empty-poll busy-wait cycles.
- **Cache-Line Alignment & Layout Concepts**: 64-byte alignment (`alignas(64)`) prevents false sharing and cache-line splits, while C++20 type traits (`POD`) enforce trivially copyable, standard-layout payloads.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- **Verified Macros & Symbols:**
  - **Attributes & Placement Macros:** `SLAB_FORCE_INLINE` (`__attribute__((flatten, always_inline)) inline` on GCC/Clang, `__forceinline` on MSVC), `SLAB_HOT`, `SLAB_COLD`, `SLAB_RESTRICT`, `SL_ALIGN` (`alignas(64)` on GCC/Clang), `SL_SECTION_HOT` (`__attribute__((section(".text.hot")))`), `SLAB_EXPERT_HOT(name)` (`[[gnu::section(".text.expert." #name), gnu::aligned(64), gnu::hot]]`).
  - **Branch & Loop Hints:** `SL_LIKELY(x)`, `SL_UNLIKELY(x)`, `SL_EXPECT_TRUE(x)`, `SL_EXPECT_FALSE(x)`, `SLAB_FLAT_PATH`, `SL_START_HOT_REGION` / `SL_END_HOT_REGION`.
  - **System & Trap Macros:** `SLAB_IOPRIO_RT` (`IOPRIO_PRIO_VALUE(IOPRIO_CLASS_RT, 0)`), `SLAB_HARDWARE_HALT()` (`__builtin_trap()` on GCC/Clang, `__debugbreak()` on MSVC).
  - **`slabflux::hw::has_hugepage_support() noexcept`**: Checks `/proc/sys/vm/nr_hugepages` for configured hugepages.
  - **`slabflux::rte::watcher_on_thread_ignition(T&, int) noexcept`**: Thread telemetry hook placeholder.
  - **`slabflux::core::POD`**: Concept requiring `std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T>`.
  - **`slabflux::core::slab_anchor_assert(T* ptr) noexcept`**: Triggers `SLAB_HARDWARE_HALT()` if `ptr == nullptr`.
  - **`slabflux::core::critical_path_step(auto& engine, auto& ingress, auto& journal)`**: Annotated `SL_SECTION_HOT SLAB_HOT`; polls `ingress.poll_next()` (issuing `_mm_pause()` when null), persists via `journal.persist_event(frame, 64, 0)`, dispatches `engine.on_fast_path(...)`, and calls `ingress.prefetch_next()`.
  - **`slabflux::core::handle_critical_error(const char* msg)`**: Annotated `SLAB_COLD`; calls `panic_log(msg)` and `std::abort()`.

## 3. References

1. Sutter, Herb. "Hardware Destructive/Constructive Interference Size", C++ Working Paper P0154R1, 2016.
2. Intel Corporation. "Intel® 64 and IA-32 Architectures Optimization Reference Manual" (Cache Physics).
