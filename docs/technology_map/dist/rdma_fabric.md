# SlabFlux Dist: RDMA Fabric ([`rdma_fabric.hpp`](../../../include/slabflux/dist/rdma_fabric.hpp))

## 1. Architectural Overview
Namespace: `slabflux::dist`

In a distributed High-Availability cluster, replicating state between an Active primary node and Passive secondary nodes over standard TCP/UDP sockets incurs kernel network-stack traversal, context switches, and CPU-driven memory copies. Even with RDMA, strict sequential DMA ordering in the PCIe Root Complex can stall high-frequency parallel write bursts. `rdma_fabric` addresses both bottlenecks as a `libibverbs`-based RoCEv2 / InfiniBand transport wrapper that opens an RDMA device, validates an active physical port, allocates a Protection Domain, and registers memory slabs via `expose_slab` with `IBV_ACCESS_RELAXED_ORDERING`. Sitting beneath distributed state-replication subsystems, it exposes SlabFlux memory regions directly to NIC DMA for sub-microsecond, zero-CPU remote reads and writes across cluster nodes without involving the host CPU in data movement.

## 2. Data Structures, Memory Layout & Alignment
- **`class alignas(64) rdma_fabric`**
  - Alignment: `alignas(64)` for cache-line isolation; non-copyable (`rdma_fabric(const rdma_fabric&) = delete;`, `rdma_fabric& operator=(const rdma_fabric&) = delete;`).
  - Private members:
    - `ibv_context* context_{nullptr}` — Opened InfiniBand/RoCEv2 device context.
    - `ibv_pd* pd_{nullptr}` — Protection Domain allocated on `context_`.
    - `ibv_mr* mr_{nullptr}` — Registered Memory Region representing the exposed Slab.
    - `struct device_list_deleter` — Custom RAII deleter for `std::unique_ptr<ibv_device*, device_list_deleter>` that invokes `::ibv_free_device_list(list)` if non-null.
  - Fallback macro: defines `IBV_ACCESS_RELAXED_ORDERING` as `(1 << 5)` if not already provided by `<infiniband/verbs.h>`.

## 3. Algorithms, Concurrency & Invariants
- **Device Discovery, Capability Probing & Active-Link Validation (`rdma_fabric(const char* device_name)`):**
  1. Enumerates RDMA devices via `::ibv_get_device_list(&num_devs)` wrapped in a `std::unique_ptr` with `device_list_deleter` for exception-free RAII cleanup on early returns.
  2. Matches `device_name` against `devs.get()[i]->name` and opens the device with `::ibv_open_device`.
  3. Queries device attributes via `::ibv_query_device(context_, &dev_attr)` and iterates over physical ports `1 .. dev_attr.phys_port_cnt` via `::ibv_query_port`, requiring at least one port in state `IBV_PORT_ACTIVE`.
  4. Allocates a Protection Domain via `::ibv_alloc_pd(context_)`. On any failure after opening the device, closes `context_` and resets it to `nullptr`.
- **RAII Teardown (`~rdma_fabric()`):** Deregisters `mr_` (`::ibv_dereg_mr`), deallocates `pd_` (`::ibv_dealloc_pd`), and closes `context_` (`::ibv_close_device`) in reverse dependency order.
- **Relaxed-Ordering Slab Registration (`expose_slab`):**
  - Verifies `pd_ != nullptr` (with `SL_EXPECT_FALSE`).
  - Registers `[slab_addr, slab_addr + size)` via `::ibv_reg_mr` with `IBV_ACCESS_LOCAL_WRITE | IBV_ACCESS_REMOTE_WRITE | IBV_ACCESS_REMOTE_READ | IBV_ACCESS_RELAXED_ORDERING`.
  - Enabling `IBV_ACCESS_RELAXED_ORDERING` allows the PCIe Root Complex to bypass strict sequential DMA ordering, preventing PCIe bus stalls during high-frequency parallel RoCEv2 write bursts.

## 4. Public API & Signatures
- `class alignas(64) rdma_fabric`
  - `explicit rdma_fabric(const char* device_name) noexcept`
  - `~rdma_fabric() noexcept`
  - `rdma_fabric(const rdma_fabric&) = delete`
  - `rdma_fabric& operator=(const rdma_fabric&) = delete`
  - `[[nodiscard]] bool expose_slab(void* slab_addr, size_t size) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
