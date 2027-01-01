# Foundation: Compile-Time Specialization & Layout in `dist`

## 1. Theoretical & Hardware Foundation
In low-latency distributed systems, runtime polymorphism, dynamic containers (`std::unordered_map`), and runtime schema reflection introduce pointer chasing, heap allocations, and branch mispredictions. The `slabflux::dist` subsystem relies on compile-time specialization and static memory geometry:

- **Template-Based Static Dispatch**: Parameterizing orchestrators over persistence types (`saga_manager<JournalType>`) allows the compiler to inline journal slot reservation and commit calls directly into the hot path (`SLAB_FORCE_INLINE`).
- **Fixed-Capacity, Bitmask-Indexed Tables**: Power-of-two window sizes (`WINDOW_SIZE = 2048`) and bounded `uint16_t` node spaces (`65536` entries) replace dynamic hash maps with flat `std::array` tables indexed by bitwise masking or direct integer lookup.
- **Explicit Cache-Line Geometry & Compiler Hints**: Using `alignas(64)` on bitmasks and 64-byte padded `saga_context` structs prevents false sharing across cores, while `__builtin_expect` / `[[likely]]` and `__builtin_ctzll` guide branch layout and bit-scanning.
- **Compile-Time Schema Identity**: Embedding a `uint64_t schema_hash` and fixed `char build_id[32]` in discovery payloads enables nodes to detect binary/schema mismatches without runtime reflection.

## 2. Grounding in Codebase
- [`include/slabflux/dist/causal_sequencer.hpp`](../../../include/slabflux/dist/causal_sequencer.hpp): `causal_sequencer` uses compile-time constants (`WINDOW_SIZE = 2048`, `MASK`, `BITMASK_COUNT = 32`), `alignas(64)` arrays, `SLAB_FORCE_INLINE`, `SL_EXPECT_TRUE`/`SL_EXPECT_FALSE`, and `__builtin_ctzll` for batch draining.
- [`include/slabflux/dist/discovery_beacon.hpp`](../../../include/slabflux/dist/discovery_beacon.hpp): `beacon_payload` (`node_id`, `schema_hash`, `build_id[32]`, `uptime_ns`) and `broadcast_identity(uint16_t id, uint64_t schema)`.
- [`include/slabflux/dist/distributed_mesh_router.hpp`](../../../include/slabflux/dist/distributed_mesh_router.hpp): `mesh_orchestrator` replaces dynamic maps with `std::array<remote_node_endpoint, 65536> cluster_map_` and `alignas(64) std::array<uint64_t, 1024> healthy_route_mask_`.
- [`include/slabflux/dist/durable_saga_orchestrator.hpp`](../../../include/slabflux/dist/durable_saga_orchestrator.hpp): `saga_context` (`alignas(64)` with `char padding[47]`) and `saga_manager<JournalType>` (`SLAB_FORCE_INLINE` methods with `__builtin_expect` / `[[likely]]`).

## 3. References
1. **Vandevoorde, D., Josuttis, N. M., & Gregor, D.** (2017). *C++ Templates: The Complete Guide*. Addison-Wesley.
2. **Stroustrup, B.** (1994). *The Design and Evolution of C++*. Addison-Wesley.
3. **Alexandrescu, A.** (2001). *Modern C++ Design: Generic Programming and Design Patterns Applied*. Addison-Wesley.
