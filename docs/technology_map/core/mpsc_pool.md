# SlabFlux Core: MPSC Pool ([`mpsc_pool.hpp`](../../../include/slabflux/core/mpsc_pool.hpp))

## 1. Architectural Overview
Using a symmetric MPMC pool or a `std::mutex`-guarded free-list in a Many-to-One topology forces the single owning compute core to pay unnecessary atomic CAS and cache-line-bouncing overhead on every allocation, while peripheral I/O or networking threads contend when returning recycled objects.

The Multi-Producer Single-Consumer (`mpsc_pool`, aliased as `asymmetric_pool`) in `slabflux::core` provides an asymmetric, lock-free object pool tailored for topologies where many peripheral systems (such as networking threads or I/O polling loops) feed memory structures back to a single deterministic compute core via a lock-free return queue (with configurable `reclaim_strategy::manual` or `automatic`). It is used directly in SlabFlux's networking subsystem (`tcp_gateway`, `public_tcp_gateway`, `ip_spatial_defragmenter_ipv6`, `quic_engine`) to manage `tcp_transmission_control_block`, `tcp_spatial_ooo_matrix`, and `hash_node` pools.

## 2. Asymmetric Synchronization
- **Single Consumer**: The single logic thread pops memory without requiring heavy atomics.
- **Multi-Producer Submit**: Producers utilize an intrusive, lock-free queue approach to submit recycled memory back to the pool, minimizing cache-line bouncing and eliminating `std::mutex` blocks on the ingestion side.

## API & Symbols Reference
- `enum class reclaim_strategy`
- `concept SlabElementMPSC`
- `struct storage_node`
- `using ValueType`
- `using asymmetric_pool`
- `make_raw()`
- `constexpr()`
- `make_batch()`
- `make()`
- `get_raw_ptr_by_id()`
- `release()`
- `release_batch()`
- `reclaim_returns()`
- `deleter_fn()`
- `capacity()`

## Internal Dependencies
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
