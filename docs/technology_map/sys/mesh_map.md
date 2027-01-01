# SlabFlux Sys: Mesh Map ([`slabflux/sys/mesh_map.hpp`](../../../include/slabflux/sys/mesh_map.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Calling `libnuma` (`numa_distance()`) at runtime or branching over non-contiguous topology structures on the hot path introduces library call overhead, cache misses, and branch misprediction penalties when selecting nearby NUMA nodes.
- **What It Is For & Where It Fits:** Queries the System Locality Information Table (SLIT) once at construction and flattens pairwise NUMA distances into a contiguous $N \times N$ matrix for thread-safe, branchless $O(1)$ nearest-neighbor lookup (`get_nearest_neighbor()`). Engineers should use it during NUMA-aware thread/memory placement or failover routing when selecting the closest distinct NUMA node without pipeline stalls.

## 1. Architectural Overview
The `mesh_map` class (declared in namespace `slabflux::core` inside `slabflux/sys/mesh_map.hpp`) performs NUMA topology calibration using Linux `libnuma`. At construction time, it queries the System Locality Information Table (SLIT) via `numa_distance()` and stores all pairwise node distances in a flattened array for $O(1)$ cache-friendly lookups.

During runtime, `get_nearest_neighbor()` identifies the closest distinct NUMA node to a given node using a branchless minimum reduction, avoiding pipeline stalls from branch mispredictions.

## 2. Data Structures, Memory Layout & Alignment
`mesh_map` maintains two private fields:

- `int max_nodes_{0}`: Total number of NUMA nodes (`numa_max_node() + 1`) when NUMA is available, or `0` otherwise.
- `std::unique_ptr<int[]> distance_matrix_`: Contiguous flattened $N \times N$ matrix (`max_nodes_ * max_nodes_` elements) indexed as `i * max_nodes_ + j` for sequential, cache-friendly traversal.

## 3. Algorithms, Concurrency & Invariants
### Topology Calibration
In `mesh_map()`:
1. Checks `numa_available() >= 0`.
2. Sets `max_nodes_ = numa_max_node() + 1` and allocates `distance_matrix_` of size `max_nodes_ * max_nodes_`.
3. Populates every `(i, j)` entry with `numa_distance(i, j)`.

### Branchless Minimum Reduction
In `get_nearest_neighbor(int current_node) const noexcept`:
- **Guard:** If `!distance_matrix_` or `current_node >= max_nodes_`, returns `current_node`.
- **Initialization:** `best_node = current_node`, `min_distance = 999999`.
- **Loop (`target` in `[0, max_nodes_)`):**
  - Reads `dist = distance_matrix_[current_node * max_nodes_ + target]`.
  - Computes `is_not_self = (target != current_node)` (`1` or `0`).
  - Computes `is_closer = (dist - min_distance) >> 31` (arithmetic right shift extracts the sign bit: `-1` / `0xFFFFFFFF` if `dist < min_distance`, `0` otherwise).
  - Computes `update_mask = is_not_self & is_closer`. Note: because `is_not_self` is `0` or `1` and `is_closer` is `0` or `-1`, `update_mask` evaluates to `1` when updating and `0` otherwise; `min_distance` and `best_node` are then updated via `(new_val & update_mask) | (old_val & ~update_mask)`.

Because `distance_matrix_` is immutable after construction, `get_nearest_neighbor()` is safe for concurrent read-only calls across threads.

## 4. Public API & Signatures
- `mesh_map::mesh_map()`: Probes `libnuma` availability and builds the flattened NUMA distance matrix.
- `int mesh_map::get_nearest_neighbor(int current_node) const noexcept`: Returns the nearest distinct NUMA node to `current_node`, or `current_node` if NUMA is unavailable or `current_node >= max_nodes_`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
