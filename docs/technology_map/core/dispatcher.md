# SlabFlux Core: Dispatcher (`pipeline`, `dispatch_unroller`, `demuxer`)

## 1. Architectural Overview
Traditional C++ event dispatchers rely on runtime type inspection (`dynamic_cast` or `typeid`), heap-allocated event wrappers, and virtual handler tables, which cause branch-prediction misses, allocator jitter, and call-stack overhead on nanosecond/microsecond hot paths. SlabFlux's end-to-end compile-time dispatch stack in `slabflux::core` eliminates these overheads by routing and executing events statically via C++20 concepts, `if constexpr`, and fold expressions—avoiding `virtual` dispatch and RTTI (`dynamic_cast`) on the hot path.

Upstream ingress paths pass 8-byte `tagged_pointer` envelopes (or AVX2 batches via `dispatch_simd`) into `demuxer<SupportedEvents...>::route`, which resolves the concrete event type by 16-bit tag and invokes `pipeline<Handlers...>::dispatch`. The pipeline unrolls handler and event DAGs at compile time, performs phase filtering and `on(...)` overload resolution, and injects matching state from `context_vault<Ctxs...>`. There is no standalone `dispatcher.hpp` in `include/slabflux/`; dispatching is implemented across [`pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp), [`dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp), [`signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp), [`context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp), and [`demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp).

## 2. Data Structures, Memory Layout & Alignment
- **`struct tagged_pointer`** ([`memory.hpp`](../../../include/slabflux/core/memory.hpp)):
  - `uint64_t data{0}`: 8-byte packed envelope with `TAG_MASK = 0xFFFF000000000000` (16-bit event ID in upper bits) and `PTR_MASK = 0x0000FFFFFFFFFFFF` (48-bit pointer in lower bits).
  - `ptr()` enforces x86-64 canonical address sign-extension via `static_cast<int64_t>(data << 16) >> 16`.
- **`template <typename... Ctxs> struct context_vault`** ([`context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp)):
  - `alignas(64) std::tuple<Ctxs...> storage_`: Cache-line-aligned, non-type-erased tuple holding context instances.
- **`template <typename... Handlers> class alignas(sizeof(void*)) pipeline`** ([`dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp)):
  - `std::tuple<Handlers...> handlers_`: Tuple storing handler instances (or lvalue references via the CTAD guide `pipeline(Handlers&...) -> pipeline<Handlers&...>`).
- **`template <DemuxableEvent... SupportedEvents> struct demuxer`** ([`demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp)):
  - Stateless router with nested `template <typename PipelineType> struct instance` holding `PipelineType& pipe`.

## 3. Algorithms, Concurrency & Invariants
- **Tag Demuxing (`demuxer::route`):**
  - Requires each `SupportedEvents` type to satisfy `DemuxableEvent` (`T::ID` convertible to `uint16_t`) and `PipelineType` to implement `dispatch(SupportedEvents&)` for every registered event (checked via `static_assert`).
  - Evaluates `current_tag == SupportedEvents::ID` across all registered event types using a non-short-circuiting fold expression, casting `tp.ptr()` to `SupportedEvents*` and invoking `pipe.dispatch(...)`.
  - `instance::dispatch_simd(__m256i vec)` stores 4 packed `tagged_pointer` values into an `alignas(32)` array and dispatches them in an unrolled loop (`#pragma GCC unroll 4`).
- **Topological Unrolling (`unroll_pipeline`, `unroll_pipeline_handlers`, `unroll_event_dag`):**
  - Handlers are topologically sorted at compile time via `topo_sort_t<unique_t<concat_t<handler_dag_t<...>...>>>`.
  - For each handler `H` accepted by `phase_filter<H>::accept<Phase>()`, `unroll_event_dag` walks `EventDag` (`event_dag_t<BaseE>`) and checks `is_handler_compatible<H, EBase, VaultInstance, ExpandedContexts>::value` before calling `try_invoke_exact`.
  - Contexts are extracted from `Vault` via `extract_ctx<Vault, Ctx>(vault)` (trying `vault.get<Ctx>()`, `vault.get_derived<Ctx>()`, or `static_cast<Ctx&>(vault)`).
  - If a handler `on(...)` overload returns `bool` and evaluates to `true`, `halted` is set to `true`, short-circuiting subsequent context matches and handlers in the pipeline. Return type `void` leaves `halted` unchanged.
- **Ephemeral Vault Fallback:** `pipeline::dispatch(ev)` derives `AllContexts = derive_context_list_t<E_DAG>`; if non-empty, it constructs a stack-local `make_vault_t<AllContexts>` (`context_vault<Ctxs...>`); otherwise it passes `std::nullptr_t` and invokes context-free `on(...)` overloads.

## 4. Public API & Usage
- **Demuxer** ([`demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp)):
  - `template <typename PipelineType> static void route(tagged_pointer tp, PipelineType& pipe) noexcept`
  - `demuxer<Events...>::instance<PipelineType>(pipe).dispatch(tp)` / `dispatch_simd(__m256i vec)`
- **Pipeline** ([`dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp)):
  - `explicit constexpr pipeline(Handlers... hs) noexcept`
  - `template <typename H> H& get() noexcept`
  - `template <typename Event> void dispatch(Event&& ev) noexcept`
  - `template <typename Vault, typename Event> void dispatch(Vault& vault, Event&& ev) noexcept`
- **Context Vault** ([`context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp)):
  - `REGISTER_CONTEXT(EventType, ...)` macro to bind context types to an event.
  - `Ctx& get() noexcept`, `const Ctx& get() const noexcept`, `TargetCtx& get_derived() noexcept`, `constexpr void clear_all() noexcept`.

## 5. Linked Headers & Related Docs
- [`include/slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)
- [`include/slabflux/pipeline/dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp)
- [`include/slabflux/pipeline/signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp)
- [`include/slabflux/pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp)
- [`include/slabflux/core/demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp)
- [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- Related: [Handler Base & DAG Traits](handler_base.md)
