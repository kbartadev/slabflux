# SlabFlux Core: Static Configuration ([`static_config.hpp`](../../../include/slabflux/core/static_config.hpp))

## 1. Architectural Overview
Parsing JSON, YAML, or environment variables at runtime introduces dynamic heap allocations (`std::string`, `std::map`), string-hashing overhead, and unpredictable branching, while scattered configuration lookups across threads risk cache-line misses.

`slabflux::core::static_config` defines a flat, 64-byte cache-line-aligned POD configuration struct designed to be loaded once (intended via `mmap` from a raw binary image) via `static_config::get()` and exposed as an immutable `const` singleton. It provides SlabFlux compute, I/O (`sq_poll_cpu_id`, `numa_node_id`), and network subsystems (`multicast_port`, `multicast_group`) with zero-allocation, constant-time access to static runtime parameters on the hot path.

## 2. Data Structures, Memory Layout & Alignment
`struct alignas(64) static_config` (cache-line aligned to 64 bytes):
- **Hardware constraints**:
  - `uint32_t primary_cpu_id`: Primary compute CPU core ID.
  - `uint32_t sq_poll_cpu_id`: Dedicated CPU core ID for `io_uring` SQPOLL kthread.
  - `uint32_t numa_node_id`: Target NUMA node identifier.
- **Network boundaries**:
  - `uint32_t multicast_port`: UDP multicast port number.
  - `char multicast_group[16]`: Fixed-size null-terminated IPv4 multicast group string buffer (no `std::string`).
- **Simulation constraints**:
  - `uint32_t max_entities`: Maximum entity count bound.
  - `float fixed_delta_time`: Fixed simulation timestep in seconds.

Total unpadded field size is `40` bytes (`4*4 + 16 + 4 + 4`), padded by `alignas(64)` to a single 64-byte cache line.

## 3. Algorithms, Concurrency & Invariants
- **Singleton Initialization**: `static_config::get()` uses a function-local `static static_config instance` initialized once via `load_from_binary("slabflux.cfg")` (C++11+ thread-safe static initialization).
- **Binary Loading**: `load_from_binary(std::string_view path)` is a private helper currently returning default hardware/network/simulation values `{4, 3, 0, 9001, "239.0.0.1", 1024, 0.01666f}`, structured to be backed by `mmap` of a raw binary configuration file matching `static_config`'s exact memory layout.
- **Immutability**: `get()` returns `const static_config&`, preventing runtime mutation by consumers.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    struct alignas(64) static_config {
        uint32_t primary_cpu_id;
        uint32_t sq_poll_cpu_id;
        uint32_t numa_node_id;
        uint32_t multicast_port;
        char multicast_group[16];
        uint32_t max_entities;
        float fixed_delta_time;

        static const static_config& get();
    };
}
```
- `static const static_config& get()`: Returns a `const` reference to the singleton `static_config` instance loaded at first access.
