# SlabFlux Core: Topology Traits ([`slabflux/core/topology_traits.hpp`](../../../include/slabflux/core/topology_traits.hpp))

## 1. Architectural Overview
Namespace: `slabflux::core`

`topology_traits.hpp` provides five compile-time parameterized routing adapters (`spsc_route`, `mpsc_fan_in_route`, `spmc_shard_route`, `mpmc_crossbar_route`, and `sharded_matrix_route`) over SlabFlux lock-free conduits (`spsc_conduit` and `mpmc_matrix_conduit`). Hand-writing producer-consumer conduit loops for each concurrency pattern duplicates boilerplate, risks non-power-of-two modulo division stalls during sharding, and misses opportunities for alias-free batching and SIMD dispatch.

Sitting between lock-free conduits and downstream `demuxer` or pipeline stages, each route class encapsulates a specific producer-consumer fan-out or fan-in shape and exposes uniform, zero-overhead batch consumption (`consume_batch`, `consume_batch_vector`, `consume_batch_count`), power-of-two bitmask routing, and token dispatch interfaces. All hot-path methods are marked `SLAB_FORCE_INLINE` and `noexcept`, using `__builtin_expect` branch hints and optional AVX2 (`__AVX2__`) 256-bit SIMD dispatch (`_mm256_load_si256` -> `demuxer.dispatch_simd`) for 8-byte primitives.

## 2. Data Structures, Memory Layout & Alignment
`topology_traits.hpp` defines five non-owning route wrapper templates that hold references to externally allocated conduits:

- **`spsc_route<T, Capacity>`**
  - `core::spsc_conduit<T, Capacity>& channel_` — reference to a single-producer, single-consumer ring conduit.
- **`mpsc_fan_in_route<ConduitType, UpstreamProducers>`**
  - `std::array<ConduitType, UpstreamProducers>& channels_` — reference to a fixed-size array of upstream conduits drained by a single consumer.
- **`spmc_shard_route<ConduitType, DownstreamConsumers>`**
  - `static_assert((DownstreamConsumers & (DownstreamConsumers - 1)) == 0, "Downstream template scaling must be a power of 2.");`
  - `static constexpr std::size_t MASK = DownstreamConsumers - 1;`
  - `std::array<ConduitType, DownstreamConsumers>& target_channels_` — reference to power-of-two sharded downstream conduits.
- **`mpmc_crossbar_route<ConduitType, UpstreamProducers, DownstreamConsumers>`**
  - `static_assert((DownstreamConsumers & (DownstreamConsumers - 1)) == 0, "Downstream template scaling must be a power of 2.");`
  - `static constexpr std::size_t MASK = DownstreamConsumers - 1;`
  - `using GridMesh = std::array<std::array<ConduitType, UpstreamProducers>, DownstreamConsumers>;`
  - `GridMesh& mesh_` — reference to a 2D `[DownstreamConsumers][UpstreamProducers]` matrix of conduits.
  - `std::size_t consumer_lane_id_` — index of the consumer lane owned by this route instance.
- **`sharded_matrix_route<T, IngressShards, ExecutionWidth>`**
  - `core::mpmc_matrix_conduit<T, 65536, IngressShards>& matrix_` — reference to a 65536-slot MPMC matrix conduit.
  - `std::size_t my_assigned_lane_id_` — assigned consumer lane index passed to `pop_batch_lane()`.

## 3. Algorithms, Concurrency & Invariants
- **Power-of-Two Bitmask Routing:** `spmc_shard_route::dispatch_token` and `mpmc_crossbar_route::push_from_producer` compute the target consumer lane via a single-cycle bitwise AND (`key & MASK`), enforced at compile time via `static_assert`.
- **Contention-Free Crossbar Matrix:** `mpmc_crossbar_route` assigns each `(consumer, producer)` pair its own dedicated `ConduitType` cell (`mesh_[target_consumer][producer_id]`), eliminating inter-producer and inter-consumer contention on individual cells.
- **Batch Draining & Fan-In:** `consume_batch` and `consume_batch_vector` pull up to `32` items per invocation into a caller-provided `batch_buffer`. In `mpsc_fan_in_route` and `mpmc_crossbar_route`, `consume_batch_count` iterates across `0 .. UpstreamProducers - 1`, stopping early if `remaining_space == 0`.
- **SIMD Vectorized Dispatch (`consume_batch_vector`):**
  - `spsc_route::consume_batch_vector` enforces `static_assert(sizeof(T) == 8, "Vectorized dispatch requires 8-byte primitives.")`.
  - Processes 4-element chunks (`read_count & ~std::size_t{3}`). Under `__AVX2__`, loads 256 bits via `_mm256_load_si256` and invokes `demuxer.dispatch_simd(vec_data)`; otherwise unrolls 4 scalar `demuxer.process(...)` calls. Any remainder (`0..3` elements) is dispatched via scalar `demuxer.process(...)`.
  - Accepts `T* __restrict__ batch_buffer` (or `typename ConduitType::value_type* __restrict__`) to permit alias-free vectorization.

## 4. Public API & Signatures

### `spsc_route<T, Capacity>`
- `explicit spsc_route(core::spsc_conduit<T, Capacity>& target_channel) noexcept`
- `SLAB_FORCE_INLINE std::size_t consume_batch_count(T* batch_buffer, std::size_t max_count) noexcept`
- `template <typename DemuxerType> SLAB_FORCE_INLINE bool consume_batch(DemuxerType& demuxer, T* batch_buffer) noexcept`
- `template <typename DemuxerType> SLAB_FORCE_INLINE bool consume_batch_vector(DemuxerType& demuxer, T* __restrict__ batch_buffer) noexcept`
- `SLAB_FORCE_INLINE bool try_push(const T& token) noexcept`

### `mpsc_fan_in_route<ConduitType, UpstreamProducers>`
- `explicit mpsc_fan_in_route(std::array<ConduitType, UpstreamProducers>& source_channels) noexcept`
- `SLAB_FORCE_INLINE std::size_t consume_batch_count(typename ConduitType::value_type* batch_buffer, std::size_t max_count) noexcept`
- `template <typename DemuxerType> SLAB_FORCE_INLINE bool consume_batch(DemuxerType& demuxer, typename ConduitType::value_type* batch_buffer) noexcept`
- `template <typename DemuxerType> SLAB_FORCE_INLINE bool consume_batch_vector(DemuxerType& demuxer, typename ConduitType::value_type* __restrict__ batch_buffer) noexcept`

### `spmc_shard_route<ConduitType, DownstreamConsumers>`
- `explicit spmc_shard_route(std::array<ConduitType, DownstreamConsumers>& target_channels) noexcept`
- `SLAB_FORCE_INLINE bool dispatch_token(std::size_t balance_key, typename ConduitType::value_type token) noexcept`

### `mpmc_crossbar_route<ConduitType, UpstreamProducers, DownstreamConsumers>`
- `using GridMesh = std::array<std::array<ConduitType, UpstreamProducers>, DownstreamConsumers>;`
- `explicit mpmc_crossbar_route(GridMesh& shared_mesh, std::size_t consumer_lane_id) noexcept`
- `SLAB_FORCE_INLINE std::size_t consume_batch_count(typename ConduitType::value_type* batch_buffer, std::size_t max_count) noexcept`
- `template <typename DemuxerType> SLAB_FORCE_INLINE bool consume_batch(DemuxerType& demuxer, typename ConduitType::value_type* batch_buffer) noexcept`
- `template <typename DemuxerType> SLAB_FORCE_INLINE bool consume_batch_vector(DemuxerType& demuxer, typename ConduitType::value_type* __restrict__ batch_buffer) noexcept`
- `SLAB_FORCE_INLINE bool push_from_producer(std::size_t producer_id, std::size_t routing_key, typename ConduitType::value_type token) noexcept`

### `sharded_matrix_route<T, IngressShards, ExecutionWidth>`
- `explicit sharded_matrix_route(core::mpmc_matrix_conduit<T, 65536, IngressShards>& shared_conduit, std::size_t lane_id) noexcept`
- `SLAB_FORCE_INLINE std::size_t consume_batch_count(T* batch_buffer, std::size_t max_count) noexcept`
- `template <typename DemuxerType> SLAB_FORCE_INLINE bool consume_batch(DemuxerType& demuxer, T* __restrict__ batch_buffer) noexcept`
- `template <typename DemuxerType> SLAB_FORCE_INLINE bool consume_batch_vector(DemuxerType& demuxer, T* __restrict__ batch_buffer) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/conduit.hpp`](../../../include/slabflux/core/conduit.hpp)
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/core/mpmc_matrix_conduit.hpp`](../../../include/slabflux/core/mpmc_matrix_conduit.hpp)
