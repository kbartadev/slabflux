# SlabFlux Compute: Physics Reactor ([`physics_reactor.hpp`](../../../include/slabflux/compute/physics_reactor.hpp))

## 1. Architectural Overview
Updating multi-lane physical or state vectors with scalar loops over unaligned arrays wastes SIMD execution width, incurs per-element load/store overhead, and risks cache-line splits across 64-byte boundaries. `slabflux::compute::physics_reactor` is a single-writer, zero-allocation, AVX-512 accelerated state-integration node designed for the SlabFlux event pipeline (`slabflux/core/pipeline.hpp`). Rather than evaluating scalar elements one by one, `on()` broadcasts each incoming cache-aligned `stimulus_event` (`intensity` and `confidence`) alongside `viscosity` across all 16 `float` lanes of `state_vector`, fusing the integration and damping steps inside 512-bit ZMM registers.

- **Namespace:** `slabflux::compute` (with `using stimulus_event = compute::stimulus_event;` and `using physics_reactor = compute::physics_reactor;` re-exported in a trailing `slabflux::compute` block)
- **Execution & Memory Model:** Single-threaded, zero-allocation, `noexcept` hot-path execution. Both `stimulus_event` and `physics_reactor::state_vector` are 64-byte aligned (`alignas(64)`) to match AVX-512 ZMM load/store boundaries and L1 cache lines. As noted in the class doc comment, callers should pass the event destination interface rather than the class itself to satisfy `meta.hpp`.

## 2. Data Structures, Memory Layout & Alignment

### `struct alignas(64) stimulus_event`
Specialized stimulus payload for physics-based state updates, cache-line aligned to 64 bytes:
- `float intensity`: Scalar stimulus intensity.
- `float confidence`: Scalar confidence weight applied to `intensity`.
- Constructor: `stimulus_event(float i, float c)` initializes `intensity(i)` and `confidence(c)`.

### `class physics_reactor`
- `static constexpr size_t STATE_SIZE = 16;` — Fixed 16-lane `float` state width (64 bytes total, matching one AVX-512 `__m512` register).
- `alignas(64) float state_vector[STATE_SIZE]{0.0f};` — 64-byte aligned state array zero-initialized at construction.
- `float viscosity;` — Damping coefficient applied on every state update.

## 3. Algorithms, Concurrency & Invariants
- **AVX-512 Fused State Integration (`on`):**
  1. Loads `state_vector` into `v_state` (`_mm512_load_ps`).
  2. Broadcasts `ev.intensity`, `ev.confidence`, and `viscosity` across all 16 lanes via `_mm512_set1_ps`.
  3. Computes the fused multiply-add `v_integrated = _mm512_fmadd_ps(v_stim, v_conf, v_state)` ($S_{\text{old}} + I \cdot C$).
  4. Applies viscosity damping: `v_res = _mm512_mul_ps(v_integrated, _mm512_sub_ps(_mm512_set1_ps(1.0f), v_visc))`, yielding:
     $$S_{\text{new}} = (S_{\text{old}} + I \cdot C) \cdot (1.0 - \text{viscosity})$$
  5. Stores `v_res` back to `state_vector` via `_mm512_store_ps`.
- **Concurrency:** No internal synchronization or atomics; `physics_reactor` assumes single-writer pipeline ownership.
- **Invariants:** `state_vector` is 64-byte aligned (`alignas(64)`), satisfying `_mm512_load_ps` and `_mm512_store_ps` alignment requirements.

## 4. Public API & Signatures

```cpp
namespace slabflux::compute {

    struct alignas(64) stimulus_event {
        float intensity;
        float confidence;

        stimulus_event(float i, float c);
    };

    class physics_reactor {
    public:
        static constexpr size_t STATE_SIZE = 16;
        alignas(64) float state_vector[STATE_SIZE]{0.0f};
        float viscosity;

        explicit physics_reactor(float v = 0.0f);

        void on(const stimulus_event& ev) noexcept;
        [[nodiscard]] float get_primary_state() const noexcept;
    };

} // namespace slabflux::compute
```

- `physics_reactor(float v = 0.0f)`: Initializes `viscosity` to `v` and `state_vector` to all zeros.
- `void on(const stimulus_event& ev) noexcept`: Pipeline entry point; updates all 16 lanes of `state_vector` in place.
- `[[nodiscard]] float get_primary_state() const noexcept`: Returns `state_vector[0]`.

## 5. Internal Dependencies
- [`slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)
