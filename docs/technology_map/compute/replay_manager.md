# SlabFlux Compute: Replay Manager ([`replay_manager.hpp`](../../../include/slabflux/compute/replay_manager.hpp))

## 1. Architectural Overview
In the event of a cluster failover or application crash, a secondary node must identically reconstruct the state of the failed node before resuming live network ingress. Simply replaying a journal, however, leaves CPU instruction caches, the Branch Target Buffer (BTB), and CPU frequency states cold—causing latency spikes and AVX downclocking jitter as soon as live traffic resumes. `slabflux::compute::replay_manager<Engine, Journal>` orchestrates deterministic recovery and silicon priming between `durable_journal` and `simd_engine`: its `sync_to_live()` method replays all journal records newer than `engine_.get_lsn()`, runs `prime_silicon()` (10,000 `SLAB_FLAT_PATH` ghost iterations via `process_warmup_ghost()`) to warm caches and the BTB, and transitions the system to `SystemState::LIVE`.

- **Namespace:** `slabflux::compute`
- **Execution & Memory Model:** Both `sync_to_live()` and `prime_silicon()` are annotated with `SLAB_COLD`—they execute on the cold startup/recovery path to prepare the hot path. The class holds non-owning references to `Engine` and `Journal` and performs no dynamic memory allocation.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename Engine, typename Journal> class replay_manager`
- `Engine& engine_;` — Reference to the deterministic compute engine (must expose `get_lsn()`, `process_event(const Event&)`, and `process_warmup_ghost()`).
- `Journal& journal_;` — Reference to the durable event journal (must expose `read_next()`, returning a pointer to an event with a `sequence_id` field, or `nullptr` at end-of-journal).
- `enum class SystemState : uint8_t { INIT, REPLAYING, WARMING, LIVE };` — Tracks the lifecycle phase of the synchronizer.
- `SystemState state_{ SystemState::INIT };` — Current phase, initialized to `SystemState::INIT`.

## 3. Algorithms, Concurrency & Invariants
`sync_to_live()` executes three sequential phases:
1. **Journal Replay Phase (`SystemState::REPLAYING`):**
   - Iterates `while (auto* event = journal_.read_next())`.
   - Checks `if (SL_EXPECT_TRUE(event->sequence_id > engine_.get_lsn()))`; events whose `sequence_id` is less than or equal to the engine's current LSN are skipped.
   - Dispatches each newer event through `engine_.process_event(*event)` and increments `replayed_count`, ensuring replayed events follow the exact same mathematical trajectory as live ingress traffic.
2. **Physical Warm-up Phase (`SystemState::WARMING`):**
   - Calls `prime_silicon()` to train the Branch Target Buffer (BTB), warm the L1/L2 instruction caches, and stabilize CPU frequency (avoiding AVX offset downclocking when switching to live traffic).
   - Runs a `SLAB_FLAT_PATH` loop for `10,000` iterations invoking `engine_.process_warmup_ghost()`, which exercises the hot-path code without mutating permanent state.
   - Defeats dead-code elimination (DCE) and aggressive unrolling via a false dependency on `uint64_t lto_defeat_counter`:
     `asm volatile("" : "+r,m"(lto_defeat_counter) : : "memory");`
     followed by `lto_defeat_counter++`.
3. **Final State Seal (`SystemState::LIVE`):**
   - Transitions `state_` to `SystemState::LIVE`, indicating the engine's LSN matches the journal tail and the silicon is primed.

- **Concurrency:** `replay_manager` is single-threaded and runs strictly before live ingress is enabled.

## 4. Public API & Signatures

```cpp
namespace slabflux::compute {

    template<typename Engine, typename Journal>
    class replay_manager {
    public:
        replay_manager(Engine& eng, Journal& jrn);

        SLAB_COLD void sync_to_live();
    };

} // namespace slabflux::compute
```

- `replay_manager(Engine& eng, Journal& jrn)`: Binds references to `engine_` and `journal_`; sets `state_` to `SystemState::INIT`.
- `SLAB_COLD void sync_to_live()`: Replays all unseen journal records into `engine_`, executes `prime_silicon()`, and transitions `state_` through `REPLAYING -> WARMING -> LIVE`.

## 5. Internal Dependencies
- [`slabflux/compute/simd_engine.hpp`](../../../include/slabflux/compute/simd_engine.hpp)
- [`slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
