# SlabFlux RTE: Fractal Node ([`slabflux/rte/fractal_node.hpp`](../../../include/slabflux/rte/fractal_node.hpp))

## 1. Architectural Overview
Composing multiple independent RTE environments—each with its own ingress polling, compute loop, and halt lifecycle—under a single parent scheduler typically forces duplicated orchestration boilerplate or heap-allocated wrapper objects.

Defined in `slabflux::rte`, `fractal_node.hpp` provides hierarchical structural continuity for the SlabFlux Real-Time Environment (RTE) through the minimal polymorphic `INode` interface (`poll()`, `halt()`) and the lightweight `fractal_node<EnvironmentT>` template adapter. This allows any environment exposing `poll_ingress_thread()`, `run_compute()`, and `halt()` to be wrapped and driven uniformly as a single pollable child node, enabling recursive $O(1)$ composition of sub-environments without duplicating orchestration logic. Because `fractal_node` holds a non-owning reference (`EnvironmentT& env_`), it introduces zero heap allocations and zero ownership overhead beyond the virtual dispatch table of `INode`, with both `poll()` and `halt()` marked `inline` and `noexcept`. It performs no internal synchronization; thread safety and core affinity depend on the wrapped `EnvironmentT`'s implementations. Use `fractal_node` when a parent runtime or orchestrator needs to compose and poll heterogeneous sub-environments uniformly without taking ownership or adding heap allocations.

## 2. Data Structures, Memory Layout & Alignment

### `INode`
Abstract base interface for any pollable and haltable RTE component:
- Virtual destructor `virtual ~INode() = default;`
- Pure virtual `poll() noexcept`
- Pure virtual `halt() noexcept`

### `template<typename EnvironmentT> class fractal_node : public INode`
- **Private Member:**
  - `EnvironmentT& env_` — Non-owning reference to the wrapped environment instance.
- **Alignment & Constraints:** No explicit `alignas` or `static_assert` constraints are declared. `EnvironmentT` must structurally provide `poll_ingress_thread()`, `run_compute()`, and `halt()` member functions callable in a `noexcept` context.

## 3. Algorithms, Concurrency & Invariants
- **Polling Sequence:** `fractal_node::poll()` executes two sequential steps on `env_`:
  1. `env_.poll_ingress_thread()` — Drains/polls the nested environment's ingress path.
  2. `env_.run_compute()` — Executes the nested environment's compute step.
- **Shutdown Sequence:** `fractal_node::halt()` delegates directly to `env_.halt()`.
- **Lifetime Invariant:** Because `env_` is stored by reference, the underlying `EnvironmentT` instance must strictly outlive the `fractal_node` wrapper.
- **Exception & Error Handling:** Both `poll()` and `halt()` are `noexcept` overrides; no exceptions may propagate across the `INode` boundary.

## 4. Public API & Signatures

### `class INode`
- `virtual ~INode() = default;`
- `virtual void poll() noexcept = 0;`
- `virtual void halt() noexcept = 0;`

### `template<typename EnvironmentT> class fractal_node : public INode`
- `explicit fractal_node(EnvironmentT& env)` — Binds the wrapper to `env`.
- `inline void poll() noexcept override` — Invokes `env_.poll_ingress_thread()` followed by `env_.run_compute()`.
- `inline void halt() noexcept override` — Invokes `env_.halt()`.
