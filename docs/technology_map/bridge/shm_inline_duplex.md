# SlabFlux Bridge: SHM Inline Duplex ([`shm_inline_duplex.hpp`](../../../include/slabflux/io/shm_inline_duplex.hpp))

## 1. Architectural Overview
Transferring high-frequency, small-payload telemetry structs (under 256 bytes) over shared memory (SHM) using standard `std::memcpy` pulls destination cache lines into the transmitting core's L1/L2 caches (write-allocate / RFO), evicting latency-critical hot-path working sets such as order books or model weights.

`shm_inline_duplex.hpp` optimizes this Inter-Process Communication (IPC) path with a bidirectional shared-memory inline slot matrix that bypasses the transmitting core's cache hierarchy using AVX-512 non-temporal streaming stores (`_mm512_stream_si512`) into `alignas(64)` slots. Telemetry and diagnostic nodes such as `telemetry_node` and `management_nanoscope` use this inline matrix to stream high-frequency metrics to external processes without polluting the hot path's L1 data cache.

## 2. L1 Cache Sovereign Siphoning
Standard memory copies (`std::memcpy`) load the destination memory address into the L1 cache before writing to it. When transferring data to another process via SHM, polluting the local L1 cache with outbound IPC data evicts the critical context (like the local Order Book or AI weights) that the hot path needs for its next operation.

The Inline Duplex neutralizes this cache poisoning:
- It utilizes SIMD `__m512i` registers to aggregate the outbound struct properties natively.
- It executes **Non-Temporal Stream** instructions (`_mm512_stream_si512`) to forcefully blast the data directly to the physical RAM banks backing the shared memory segment.
- This ensures the data reaches the receiving process across the PCIe/memory bus while leaving the transmitting core's L1/L2 caches completely untouched.

## 3. Zero-Copy Inlining
Rather than allocating intermediate node structures to track data over the bridge (the standard pointer-moving bridge pattern), the `shm_inline_duplex` relies on raw byte-copies of `alignas(64)` structs physically embedded into the shared matrix slots. 
This flattens the memory layout and provides extreme spatial locality for the receiving process.

## 4. Application
This module is heavily utilized by the `telemetry_node` and `management_nanoscope`. It allows the trading and AI cores to blast millions of sub-microsecond diagnostic metrics into external visualization processes without degrading deterministic trading latencies.

## API & Symbols Reference
- `struct shm_inline_layout_synthesizer`
- `struct shm_slot`
- `struct shm_control_block`
- `struct shm_data_matrix`
- `using Synthesis`
- `process_egress_burst()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
