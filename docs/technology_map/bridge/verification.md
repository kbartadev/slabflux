# SlabFlux Core: Formal Verification Architecture

## Background & Purpose
- **Why It Exists (The Problem):** Runtime unit tests cannot exhaustively prove that large, template-composed execution graphs are free of cyclic inheritance, priority contradictions, or cross-phase handler conflicts; discovering structural bugs at runtime on a hot path risks non-deterministic dispatch or silent side-effect bleed.
- **What It Is For & Where It Fits:** Provides compile-time static verification (`verify_phase_mutual_exclusivity` in `slabflux/pipeline/phase_engine.hpp`, `topology::count_descendants`, `topology::topological_sort`) alongside the adversarial `meta_compiler_test` CTest target (`CMakeLists.txt`). Engineers use it to enforce pipeline topology and phase invariants at compile time and in CI before binaries are deployed.

## 1. Architectural Overview
In an environment where execution graphs span dozens of namespaces and hardware boundaries, runtime testing is insufficient. The SlabFlux Verification suite is a hermetic compile-time boundary that mathematically enforces the absence of cycles, data races, and illegal phase crossings *before* a binary is ever emitted.

## 2. Adversarial Meta-Compiler (`meta_compiler_test`)
To prove that the static Abstract Syntax Tree (AST) analyzer is flawless, the framework utilizes an adversarial test suite.
- It deliberately attempts to inject cyclical inheritance dependencies (e.g., A inherits from B, B inherits from C, C inherits from A).
- It attempts to map invalid context bindings or contradict priority boundaries.
- The test framework validates that the Meta-Compiler successfully identifies, isolates, and terminates compilation for every malicious insertion, proving the resilience of the static analysis tools.

## 3. Phase Exclusivity Validation
The `verify_phase_mutual_exclusivity` evaluator executes SFINAE-based introspection across every `Handler` passed to the `pipeline`.
- It strictly forbids a handler from defining a class-level phase tag (e.g., `using phase_tag = PhaseX`) while simultaneously defining signature-level phases (e.g., `void on(Event&, PhaseY&)`).
- This guarantees that mathematically incompatible domains do not silently intersect on the identical Cartesian pipeline dispatch matrix, eliminating side-effect bleed.

## 4. Topological DAG Assertions
The routing pipeline relies on the compilation engine to flatten trees into executable lists.
- The verification suite evaluates `topology::count_descendants` and `topology::topological_sort` outputs via `static_assert` comparisons against known-good literal arrays.
- It ensures that the dispatcher accurately respects Priority Tiebreakers and Leaf-First unwinding algorithms (Axiom III).

## 5. Continuous Integration (CI) Validation
Rather than utilizing restrictive local build locks or proprietary stamp files, SlabFlux integrates mathematical verification natively through CMake's CTest framework.
- The `meta_compiler_test` executes as a standard open-source verification target (`make test`).
- Automated CI/CD pipelines can enforce the test pass before allowing deployment to production environments, preserving developer agility while mathematically guaranteeing architectural integrity without patent infringement risk.
