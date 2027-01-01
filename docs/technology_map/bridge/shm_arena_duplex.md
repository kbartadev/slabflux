# SlabFlux Bridge: SHM Arena Duplex ([`shm_arena_duplex.hpp`](../../../include/slabflux/io/shm_arena_duplex.hpp))

## 1. Architectural Overview
Standard OS IPC mechanisms such as sockets and pipes incur kernel-stack copies and syscall overhead, while raw pointer sharing over `mmap` shared memory breaks across processes because Linux Address Space Layout Randomization (ASLR) maps the same shared memory segment at different virtual base addresses in each process. Full serialization avoids pointer crashes but adds unacceptable CPU and allocation overhead on the hot path.

`shm_arena_duplex.hpp` provides a bidirectional shared-memory matrix wrapper that neutralizes ASLR mismatches without heavy serialization. Integrating tightly with `slabflux::core::offset_ptr<T>`, it translates absolute pointers into 32-bit base-relative offsets on egress and projects them back against the receiver's local arena base on ingress, enabling `slabflux::reactor` (`reactor.hpp`) to share deeply linked arena-backed structures (such as ASTs, fragmented strings, or trees) across process boundaries with O(1) zero-copy pointer translation.

## 2. Relative Offset Translation
When Process A maps `/dev/shm/matrix`, it might be placed at virtual address `0x7000`. When Process B maps the identical file, it might be placed at `0x9000`. If Process A writes a raw pointer (`0x7050`) into the shared memory, Process B will inevitably segfault when trying to read it.

The Arena Duplex intercepts absolute pointers at the boundary:
- Before transmission into the SHM boundary, the arena computes the distance between the absolute pointer and the base address of its local SHM mapping.
- It strips the absolute `T*` memory address down to a raw 32-bit integer offset.
- Only this relative offset is written into the shared memory ring.

## 3. Deserialization Projection
Upon receiving the payload:
- Process B reads the 32-bit integer offset.
- It reconstructs a valid, local absolute pointer by simply adding the offset to its own local SHM mapping's base address.

This achieves O(1) zero-cost serialization/deserialization. It mathematically guarantees memory safety between disparate processes mapping the identical SHM file at completely different virtual address horizons.

## 4. Integration with `offset_ptr`
The system integrates tightly with the `slabflux::core::offset_ptr<T>` smart pointer. This wrapper acts syntactically identical to standard pointers (`*`, `->`), but automatically handles the relative base-offset calculation under the hood, making cross-process data sharing transparent to the developer.

## API & Symbols Reference
- `struct shm_arena_layout_synthesis`
- `struct zero_copy_descriptor`
- `struct shm_control_block`
- `struct shm_data_matrix`
- `using Synthesis`
- `process_egress_burst()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
