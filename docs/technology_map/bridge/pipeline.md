# SlabFlux BRIDGE: Pipeline ([`slabflux/bridge/pipeline.hpp`](../../../include/slabflux/bridge/pipeline.hpp))

## 1. Architectural Overview
Namespace: `slabflux::bridge` (helpers in `slabflux::bridge::detail`)

Conventional event-processing pipelines rely on virtual dispatch (`std::vector<std::unique_ptr<Handler>>`), `std::function` type erasure, or runtime `dynamic_cast` checks to route events across hierarchical types and strategies. Those mechanisms inhibit compiler inlining, cause indirect-branch misprediction, and introduce heap allocation overhead.

`slabflux::bridge::pipeline` replaces those virtual strategy chains with a compile-time, zero-overhead dispatch engine that routes a `core::event_ptr<Event>` and a mutable `ContextType` (from `core/physics.hpp` and `core/context.hpp`) through a static tuple of strategy objects into an inlined, zero-allocation call sequence. Execution unfolds across three compile-time axes:
1. **Axis 1 — Pipeline Sequence (X):** Iterates over `Strategies...` in order using a C++17 fold expression (`std::apply` with `&&` short-circuiting). If any strategy transfers or clears ownership of `ev`, downstream strategies are skipped.
2. **Axis 2 — Data Depth (Y):** Recursively walks the event's `base_type` inheritance chain (detected via `detail::has_base_type_v`) from the root base data layer down to `OriginalEvent`.
3. **Axis 3 — Strategy Depth (Z) & Context Projection (W):** For each data layer, recursively walks the strategy's `base_type` chain and probes `on(...)` overloads via C++20 `requires` expressions, binding only the arguments the strategy layer declares.

All hot-path dispatch functions are marked `SLAB_FORCE_INLINE`.

## 2. Data Structures & Memory Layout
- `detail::has_base_type<T, typename = void>` / `detail::has_base_type_v<T>`: SFINAE type trait detecting whether `typename T::base_type` is well-formed.
- `template <typename... Strategies> class pipeline`:
  - `std::tuple<Strategies&...> strategies_`: Stores non-owning references to the strategy instances passed at construction; introduces no heap allocation or virtual dispatch table.

## 3. Algorithms & Invariants
1. **Context Socket Binding (`dispatch`):**
   - Returns immediately if `!ev` (`[[unlikely]]`).
   - Sets `ctx._active_smart_ptr = &ev;` before invoking strategies so a bridge/strategy can inspect or steal ownership of the active `event_ptr`.
   - Unrolls `strategies_` via `(trigger_chip(strat, ev, ctx) && ...)`. `trigger_chip` runs `execute_data_axis<OriginalEvent, OriginalEvent>(s, ev, ctx)` and returns `static_cast<bool>(ev)`.
   - Unplugs `ctx._active_smart_ptr = nullptr;` after traversal and executes `if (!ev) ev.detach();` as a safety net.
2. **Base-to-Derived Axis Traversal:**
   - `execute_data_axis` recurses on `CurrentDataLayer::base_type` first, then checks `if (ev) [[likely]]` before invoking `execute_strategy_axis`.
   - `execute_strategy_axis` recurses on `CurrentStrategyLayer::base_type` first (casting `s` to `typename CurrentStrategyLayer::base_type&`), then checks `if (ev) [[likely]]` before casting `ev.get()` to `DataLayer*` and probing `on(...)`.
3. **Cascading Signature Probes (Priority Order):**
   - `st.on(dl, cx)` -> `s.on(*data_ptr, ctx)` (Event + Context)
   - `st.on(dl)` -> `s.on(*data_ptr)` (Event only)
   - `st.on(cx)` -> `s.on(ctx)` (Context only)
   - `st.on()` -> `s.on()` (Void trigger)

## 4. Public API & Signatures
```cpp
namespace slabflux::bridge::detail {
    template <typename T, typename = void>
    struct has_base_type : std::false_type {};

    template <typename T>
    struct has_base_type<T, std::void_t<typename T::base_type>> : std::true_type {};

    template <typename T>
    inline constexpr bool has_base_type_v = has_base_type<T>::value;
}

namespace slabflux::bridge {
    template <typename... Strategies>
    class pipeline {
    public:
        explicit pipeline(Strategies&... s);

        template <typename Event, typename ContextType>
        SLAB_FORCE_INLINE void dispatch(core::event_ptr<Event>& ev, ContextType& ctx);
    };
}
```

## 5. Internal Dependencies
- [`slabflux/core/physics.hpp`](../../../include/slabflux/core/physics.hpp)
- [`slabflux/core/context.hpp`](../../../include/slabflux/core/context.hpp)
