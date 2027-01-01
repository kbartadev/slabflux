# SlabFlux Automation: Fused Network Pipeline ([`slabflux/automation/fused_network_pipeline.hpp`](../../../include/slabflux/automation/fused_network_pipeline.hpp))

## 1. Architectural Overview
Namespace: `slabflux::automation`

`fused_network_pipeline` drives a three-thread, hardware-pinned network processing grid (Cores 1, 2, and 3 via `core::hardware_topology::pin_thread`) over a POSIX socket descriptor (`socket_fd_`). Running socket `recv()`, protocol framing, and downstream business logic on a single OS-scheduled thread mixes kernel-call blocking with compute work, while OS thread migration across CPU cores invalidates L1/L2 caches and causes unpredictable latency spikes; conversely, naive multi-threaded pipelines allocate per-packet buffers on the heap or lock shared queues between stages.

To achieve deterministic thread placement with zero heap allocation on the hot path, `fused_network_pipeline` decouples bare-metal L4/L5 socket ingress and transport defragmentation (`Stage1Lane` / `Stage1Route`) from downstream business execution (`Stage2Lane` / `Stage2Route`). The ingress thread pulls pre-allocated `raw_tcp_frame` buffers from `Stage1Lane`'s slab pool, reads socket data, and pushes `core::tagged_pointer` tokens into `Stage1Route` for `Stage1Lane` defragmentation and `Stage2Lane` business execution, with a compile-time `VectorizedStream` switch selecting SIMD vector streaming versus single-tick execution. Use it when building a dedicated, core-pinned TCP ingress-to-automation pipeline.

`flat_binary_parser` provides a companion compile-time fixed-size frame parser for `std::string_view` buffers.

## 2. Data Structures, Memory Layout & Alignment

### `struct flat_binary_parser`
- `struct parsing_state`:
  - `std::size_t total_bytes_consumed{0}`
  - `void reset() noexcept` — resets `total_bytes_consumed` to `0`.

### `class fused_network_pipeline<Stage1Lane, Stage1Route, Stage2Lane, Stage2Route, VectorizedStream = true>`
- **Template Parameters:**
  - `Stage1Lane`: Type-deduced `core::pipeline_lane` for L4/L5 ingress defragmentation; must expose `get_pool()`, `execute_vector_stream(Stage1Route&)`, and `execute_tick(Stage1Route&)`.
  - `Stage1Route`: Policy trait handling Stage 1 routing; must expose `push_to_matrix(core::tagged_pointer)`.
  - `Stage2Lane`: Type-deduced `core::pipeline_lane` for downstream business execution.
  - `Stage2Route`: Policy trait handling Stage 2 routing.
  - `VectorizedStream` (`bool`, default `true`): Compile-time switch selecting `execute_vector_stream` (`true`) or `execute_tick` (`false`).
- **Private Members:**
  - `int socket_fd_`
  - `std::atomic<bool> running_{true}`
  - `std::thread ingress_thread_`, `stage1_thread_`, `stage2_thread_`
  - `Stage1Route& stage1_route_`, `Stage2Route& stage2_route_`
  - `Stage1Lane& stage1_lane_`, `Stage2Lane& stage2_lane_`
- **Copy Semantics:** Non-copyable (`fused_network_pipeline(const fused_network_pipeline&) = delete`, copy assignment deleted).

## 3. Algorithms, Concurrency & Invariants
- **Hardware-Pinned 3-Thread Grid (`start_hardware_grid()`):**
  1. **Stage 2 Worker (`stage2_thread_`, Core 3):** Calls `core::hardware_topology::pin_thread(3)`. Loops while `running_.load(std::memory_order_relaxed)` (`SL_EXPECT_TRUE`), invoking `stage2_lane_.execute_vector_stream(stage2_route_)` or `stage2_lane_.execute_tick(stage2_route_)` per `if constexpr (VectorizedStream)`. On idle (`!worked`), issues `_mm_pause()` on x86_64.
  2. **Stage 1 Worker (`stage1_thread_`, Core 2):** Calls `core::hardware_topology::pin_thread(2)`. Runs the identical dispatch loop over `stage1_lane_` and `stage1_route_`.
  3. **Ingress Engine (`ingress_thread_`, Core 1):** Calls `core::hardware_topology::pin_thread(1)`. On each iteration:
     - Acquires a fresh frame from the slab pool via `stage1_lane_.get_pool().make_raw()` (retrying if null; never reuses a stack-local address across threads).
     - Calls `::recv(socket_fd_, frame->data, 1460, MSG_NOSIGNAL)` (`MSG_NOSIGNAL` defaults to `0` if undefined).
     - On `n <= 0` (`__builtin_expect(n <= 0, 0)`): if `n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)`, issues `_mm_pause()` and continues; otherwise releases `frame` via `stage1_lane_.get_pool().release(frame)` and breaks out of the ingress loop.
     - On `n > 0`: populates `frame->payload_length = static_cast<uint16_t>(n)` and `frame->connection_id = static_cast<uint32_t>(socket_fd_)`, packs `core::tagged_pointer::pack(transport::raw_tcp_frame::ID, frame)`, and spins on `while (!network_target_route.push_to_matrix(token))` with `_mm_pause()` until accepted.
- **Shutdown:** `~fused_network_pipeline()` stores `false` into `running_` (`std::memory_order_relaxed`) and joins `ingress_thread_`, `stage1_thread_`, and `stage2_thread_` if joinable.

## 4. Public API & Signatures
```cpp
namespace slabflux::automation {

struct flat_binary_parser {
    struct parsing_state {
        std::size_t total_bytes_consumed{0};
        void reset() noexcept;
    };

    template <typename TargetFrame>
    inline static transport::parser_status parse(
        std::string_view buffer,
        parsing_state& state
    ) noexcept;
};

template <
    typename Stage1Lane,
    typename Stage1Route,
    typename Stage2Lane,
    typename Stage2Route,
    bool VectorizedStream = true
>
class fused_network_pipeline {
public:
    explicit fused_network_pipeline(
        int socket_fd,
        Stage1Lane& s1_lane, Stage1Route& s1_route,
        Stage2Lane& s2_lane, Stage2Route& s2_route
    ) noexcept;

    ~fused_network_pipeline() noexcept;

    fused_network_pipeline(const fused_network_pipeline&) = delete;
    fused_network_pipeline& operator=(const fused_network_pipeline&) = delete;
};

} // namespace slabflux::automation
```
- `flat_binary_parser::parse<TargetFrame>(buffer, state)`: Returns `transport::parser_status::INCOMPLETE` (with `state.total_bytes_consumed = 0`) if `buffer.size() < sizeof(TargetFrame)`, or `transport::parser_status::OK` (with `state.total_bytes_consumed = sizeof(TargetFrame)`) otherwise.
- `fused_network_pipeline(...) noexcept`: Stores references to the lanes and routes and immediately launches all three pinned worker threads via `start_hardware_grid()`.

## 5. Internal Dependencies
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp)
- [`slabflux/transport/baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp)
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
- [`slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp)
