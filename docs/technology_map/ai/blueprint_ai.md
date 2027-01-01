# Blueprint: Deterministic AI & Cognitive Compute

**Headers:** [`include/slabflux/ai/cognitive_stimulus.hpp`](../../../include/slabflux/ai/cognitive_stimulus.hpp), [`include/slabflux/ai/deterministic_ai_core.hpp`](../../../include/slabflux/ai/deterministic_ai_core.hpp)

## 1. Architectural Role
The `ai` subsystem executes deterministic, zero-allocation tensor state updates on the hot path in response to `cognitive_stimulus` events. It eliminates `libm` transcendental jitter by using constexpr activation approximations and hardware-aligned SIMD loops (AVX-512F, AVX2, or scalar fallback), with optional CUDA heterogeneous offload for large tensors (`CAPACITY > 1024 * 1024` when `__CUDACC__` or `SLABFLUX_ENABLE_CUDA` is defined).

## 2. Core Components & API Quick-Reference

### `slabflux::ai::cognitive_stimulus` (`cognitive_stimulus.hpp`)
Cache-tiled input stimulus (`alignas(64)`, 1024 bytes total; `static_assert(sizeof(cognitive_stimulus) % 64 == 0)`):
- **Fields**: `uint32_t raw_token`, `float confidence`, `uint64_t source_lsn`, `uint32_t _pad`, `uint8_t _tensor_pad[1004]`.
- **Constructors**:
  - `constexpr cognitive_stimulus() noexcept` — Zero-initializes all fields.
  - `cognitive_stimulus(uint32_t token, float conf)` — Sets `raw_token`, `confidence`, and zeroes `source_lsn` and `_pad`.

### Geometry & Activation Policies (`deterministic_ai_core.hpp`)
- **`tensor_shape<size_t Rows, size_t Cols>`**: Exposes `ROWS`, `COLS`, and `total_elements = Rows * Cols`.
- **`fast_inference_policy`** (`value_type = float`):
  - `static constexpr SLAB_FORCE_INLINE float activate(float x) noexcept` — Branchless ReLU (`x > 0.0f ? x : 0.0f`).
  - `static constexpr SLAB_FORCE_INLINE float sigmoid(float x) noexcept` — 3rd-order minimax approximation over `[-5.0f, 5.0f]`, clamped to `0.0f` / `1.0f` outside.
- **`fixed_point_policy<int FractionalBits = 8>`** (`value_type = int32_t`):
  - `SCALE = 1 << FractionalBits`, `activate(int32_t x)`, `mul(int32_t a, int32_t b)`.

### `slabflux::ai::deterministic_ai_core<Shape = tensor_shape<32, 8>>` (`deterministic_ai_core.hpp`)
- **Constraints & Constants**: `using value_type = float;`, `static constexpr size_t CAPACITY = Shape::total_elements;`, `static_assert(Shape::total_elements % 16 == 0)`.
- **State**: `alignas(64) float memory_state[CAPACITY]{0.0f}`, `alignas(64) float weight_matrix[CAPACITY]{1.0f}`, `float eta`, `const security::semiotic_tapestry* tapestry_{nullptr}`, and `agnosia_sink_t aphasic_horizon_[256]`.
- **Key Methods**:
  - `explicit deterministic_ai_core(float e = 0.15f)` — Initializes `aphasic_horizon_` (`[0]` -> `execute_valid_inference`, `[1..255]` -> `execute_void_inference`).
  - `void bind_tapestry(const security::semiotic_tapestry* tapestry) noexcept` — Attaches an anomaly tapestry for `engrave_anomaly(fray, lsn)`.
  - `[[nodiscard]] SLAB_FORCE_INLINE std::span<const float, CAPACITY> view_state() const noexcept`
  - `SLAB_FORCE_INLINE void load_weights(std::span<const float, CAPACITY> new_weights) noexcept`
  - `template <typename VecT, typename FormulaTransform> SLAB_FORCE_INLINE void compute_stream_internal(FormulaTransform&& transform) noexcept` — Unrolled (`#pragma GCC unroll 4`) 64-byte (`__m512`) or 32-byte (`__m256`) aligned load/transform/store loop.
  - `template <typename FormulaTransform> SLAB_FORCE_INLINE void compute_stream(FormulaTransform&& transform) noexcept` — Compile-time SIMD width dispatch.
  - `void on(const cognitive_stimulus& ev) noexcept` — Updates `M_new = (M_old * (1 - eta)) + (confidence * W_old)` via CUDA (if enabled and `CAPACITY > 1024 * 1024`), AVX-512F, AVX2, or scalar fallback. Detects NaN/Inf (`_mm512_fpclass_ps_mask(..., 0x99)` / `_CMP_UNORD_Q` / `!std::isfinite`), zeroes poisoned lanes, clamps to `[1e-5f, 1e6f]`, and dispatches `aphasic_horizon_[aggregated_fray]` (fray code `2` on poison).
  - `void on(const mesh::origin_reset_event& ev) noexcept` — Zeroes `memory_state` using non-temporal `_mm512_stream_ps` stores followed by `_mm_sfence()`.

## 3. Integration & Constraints
- **Alignment & Sizing**: `Shape::total_elements` must be a multiple of 16 for ZMM loads; `memory_state` and `weight_matrix` are `alignas(64)`.
- **Cache Preservation**: `on(origin_reset_event)` uses streaming stores (`_mm512_stream_ps`) + `_mm_sfence()` to avoid polluting L1/L2/L3 caches.
- **Headers**: [`cognitive_stimulus.hpp`](../../../include/slabflux/ai/cognitive_stimulus.hpp), [`deterministic_ai_core.hpp`](../../../include/slabflux/ai/deterministic_ai_core.hpp)
- **Related Docs**: [ai.index.md](ai.index.md), [cognitive_stimulus.md](cognitive_stimulus.md), [deterministic_ai_core.md](deterministic_ai_core.md), [foundation_ai.md](foundation_ai.md)
