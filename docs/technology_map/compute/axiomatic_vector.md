# SlabFlux Compute: Axiomatic Vector ([`slabflux/compute/axiomatic_vector.hpp`](../../../include/slabflux/compute/axiomatic_vector.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Raw SIMD intrinsics and unchecked lane masks allow silent state corruption—such as mismatched lane counts, partially initialized vectors, non-zero values in inactive ("vacuum") lanes, or non-contiguous active masks—to propagate undetected through compute pipelines.
- **What It Is For & Where It Fits:** `slabflux::compute::axiomatic` (`VectorLane<T, N>`, `Validated<T>`, `ErrorLattice`) provides a `constexpr`, zero-allocation algebraic model of SIMD lanes that encodes structural invariants as a prime-factorized error lattice. Use it for compile-time and unit-test verification (`tests/compute/axiomatic_vector_test.cpp`) of lane masking, construction, and addition invariants independent of hardware intrinsics.

## 1. Architectural Overview
`slabflux::compute::axiomatic` implements a Gödel-Lattice axiomatic SIMD vector representation that enforces mathematical correctness of lane operations at compile time and runtime via Prime Factorization Posets, without relying on hardware intrinsics.

- **Namespace**: `slabflux::compute::axiomatic` (with sub-namespaces `ErrorLattice` and `tdd_proofs`).
- **Execution & Memory Model**: Pure `constexpr` value-type containers (`VectorLane<T, N>` and `Validated<T>`) with zero dynamic allocation. All lattice operations, invariant checks, and algebraic lane operations are `constexpr`-evaluable.
- **Error Model**: Errors are modeled as nodes in a partially ordered set (lattice) encoded by prime-factorized `uint64_t` values rather than flat enums, so divisibility (`state % error == 0`) encodes containment (`A <= B` in the lattice).

## 2. Data Structures, Memory Layout & Alignment

### `ErrorLattice` (`namespace`)
- `using Node = uint64_t`
- **Base Primes**:
  - `NoError = 1`
  - `InvalidStateBase = 2`
  - `LaneMismatchBase = 3`
  - `ContinuumFaultBase = 5`
- **Composite Lattice Nodes**:
  - `InvalidState = InvalidStateBase` (`2`)
  - `LaneCountMismatch = LaneMismatchBase` (`3`)
  - `InvalidMask = InvalidStateBase * ContinuumFaultBase` (`10`) — absorbs `InvalidState`.
  - `TopologyViolation = InvalidMask * LaneCountMismatch` (`30`) — supremum of structural failures.

### `Validated<T>`
Monadic container that prevents silent extraction of a poisoned state:
- `T manifold_` — wrapped value.
- `ErrorLattice::Node state_` — lattice error state.

### `VectorLane<typename T, size_t N>`
- **Compile-time constraint**: `static_assert(N > 0, "Axiom 1 Violation: Manifold dimension N must be strictly positive.")` (Axiom 1: Topological Boundedness).
- **Fields**:
  - `T data_[N]{}` — zero-initialized lane values.
  - `bool mask_[N]{}` — substance field indicating active (`true`) vs. vacuum (`false`) lanes.

## 3. Algorithms, Concurrency & Invariants
- **Lattice Operations**:
  - `gcd(a, b)` — Euclidean greatest common divisor.
  - `Join(a, b)` — Supremum (least common multiple): `(a * b) / gcd(a, b)`, returning `0` if either operand is `0`.
  - `Meet(a, b)` — Infimum (`gcd(a, b)`).
  - `Has(state, error)` — Containment test `(state % error) == 0`.
- **Manifold Invariants (`check_invariants`)**:
  - **Axiom 3 (Topological Continuum)**: Scans `0 .. N - 1`; once a vacuum (`!mask_[i]`) is observed, any subsequent active lane (`mask_[i] == true`) indicates a structural hole and joins `InvalidMask` and `TopologyViolation` into the error state.
  - **Axiom 2 (Algebraic Consistency)**: Any inactive lane (`!mask_[i]`) with a non-default value (`data_[i] != T{}`) represents a "dirty zero" and joins `InvalidState`.
- **Ontological Construction (`VectorLane::construct`)**:
  - If `count < N`, joins `InvalidState` (partial initialization).
  - Copies `min(count, N)` elements, zeroing `data_[i]` whenever `masks[i]` is `false`, and zero-fills any tail `iter .. N - 1` with `mask_[i] = false`, `data_[i] = T{}`.
  - Joins `lane.check_invariants()` before returning `Validated<VectorLane<T, N>>`.
- **Algebraic Addition (`VectorLane::add<M>`)**:
  - If `N != M` (`if constexpr`), joins `LaneCountMismatch` and `TopologyViolation`.
  - Over `0 .. min(N, M) - 1`, sets `result.mask_[i] = this->mask_[i] && other.read_mask(i)` and `result.data_[i] = result.mask_[i] ? (this->data_[i] + other.read_data(i)) : T{}`.
  - Joins `result.check_invariants()` and returns `Validated<VectorLane<T, N>>`.
- **Extraction (`Validated::extract_or_panic`)**: Throws `"Axiomatic Collapse: Attempted to extract a poisoned Validated state."` if `!is_pure()`.
- **Compile-Time TDD Proofs (`tdd_proofs`)**: `static_assert` proofs verify `prove_invalid_mask()` (`{true, false, true}` -> `TopologyViolation`), `prove_mismatched_lanes()` (`N=2` + `M=3` -> `LaneCountMismatch`), and `prove_partial_initialization()` (`count=1` for `N=4` -> `InvalidState`).

## 4. Public API & Signatures
- `namespace ErrorLattice`:
  - `constexpr Node gcd(Node a, Node b)`
  - `constexpr Node Join(Node a, Node b)`
  - `constexpr Node Meet(Node a, Node b)`
  - `constexpr bool Has(Node state, Node error)`
- `template <typename T> class Validated`:
  - `constexpr Validated(const T& manifold, ErrorLattice::Node state)`
  - `constexpr ErrorLattice::Node state() const noexcept`
  - `constexpr bool is_pure() const noexcept`
  - `constexpr const T& extract_or_panic() const`
  - `constexpr Validated<T> escalate(ErrorLattice::Node additional_error) const noexcept`
- `template <typename T, size_t N> class VectorLane`:
  - `constexpr VectorLane() = default`
  - `constexpr ErrorLattice::Node check_invariants() const noexcept`
  - `static constexpr Validated<VectorLane<T, N>> construct(const T* values, const bool* masks, size_t count) noexcept`
  - `template <size_t M> constexpr Validated<VectorLane<T, N>> add(const VectorLane<T, M>& other) const noexcept`
  - `constexpr bool read_mask(size_t i) const noexcept`
  - `constexpr T read_data(size_t i) const noexcept`
