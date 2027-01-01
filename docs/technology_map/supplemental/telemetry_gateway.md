# SlabFlux Supplemental: Telemetry Gateway ([`slabflux/supplemental/telemetry_gateway.hpp`](../../../include/slabflux/supplemental/telemetry_gateway.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Exposing live runtime metrics (pool utilization, conduit queue depth, timing-wheel ticks, uptime) over HTTP directly from worker threads or under shared mutexes would introduce TCP socket syscalls, string formatting, and lock contention onto the deterministic hot path.
- **What It Is For & Where It Fits:** `telemetry_gateway.hpp` provides a standalone HTTP/1.1 JSON metrics server (`telemetry_gateway`) in `slabflux::supplemental` that runs on a detached background thread and reads `const` references to a `SlabAllocator`, `Conduit`, and `TimingWheel` to serve `GET /metrics`. Use it to monitor SlabFlux pool, conduit, and timing-wheel health out-of-band via HTTP without disturbing core execution threads.

## 1. Architectural Overview
Namespace: `slabflux::supplemental`

`telemetry_gateway.hpp` implements a standalone HTTP/1.1 JSON metrics server (`telemetry_gateway`) that runs on a detached background thread. It samples read-only state from a `SlabAllocator`, `Conduit`, and `TimingWheel` via `const` references, isolating socket I/O and string formatting from the deterministic hot path.

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename SlabAllocator, typename Conduit, typename TimingWheel> class telemetry_gateway`**:
  - `uint16_t port_`: TCP listen port.
  - `int server_fd_{-1}`: Listening socket file descriptor.
  - `std::atomic<bool> is_running_{false}`: Atomic lifecycle flag controlling `worker_loop()`.
  - `const SlabAllocator& memory_pool_`: Reference to the slab pool (`get_free_count()`, `get_total_count()`).
  - `const Conduit& hot_conduit_`: Reference to the hot conduit (`approx_size()`).
  - `const TimingWheel& timing_wheel_`: Reference to the timing wheel (`get_current_tick()`).
  - `std::chrono::time_point<std::chrono::steady_clock> start_time_`: Startup timestamp recorded in `start()` for uptime calculation.

## 3. Algorithms, Concurrency & Invariants
- **Server Initialization (`start()`)**:
  - Records `start_time_ = std::chrono::steady_clock::now()`.
  - On Windows (`_WIN32`), initializes Winsock via `WSAStartup(MAKEWORD(2, 2), &wsaData)`.
  - Creates an IPv4 TCP socket (`AF_INET, SOCK_STREAM`), enables `SO_REUSEADDR`, binds to `INADDR_ANY:port_`, and calls `listen(server_fd_, 10)`.
  - Throws `std::runtime_error` on `socket`, `bind`, or `listen` failure.
  - Sets `is_running_ = true`, logs the listening URL (`http://localhost:<port_>/metrics`) to `std::cout`, and spawns `std::thread(&telemetry_gateway::worker_loop, this).detach()`.
- **Background Request Loop (`worker_loop()`)**:
  - Blocks on `accept(server_fd_, ...)` while `is_running_` is true; skips failed accepts (`client_fd < 0`).
  - Reads up to 1024 bytes via `recv` into a stack buffer.
  - Samples metrics from the core components:
    - `uptime_sec`: elapsed seconds since `start_time_`.
    - `free_blocks` / `total_blocks` / `utilization_percent` (`100.0 - ((double)free_blocks / total_blocks * 100.0)`).
    - `conduit_size` (`hot_conduit_.approx_size()`).
    - `current_tick` (`timing_wheel_.get_current_tick()`).
  - Formats a JSON payload and sends an `HTTP/1.1 200 OK` response with `Content-Type: application/json`, `Connection: close`, and `Content-Length`, then closes `client_fd`.
- **Shutdown (`stop()` / `~telemetry_gateway()`)**:
  - Sets `is_running_ = false` and closes `server_fd_` (`closesocket` + `WSACleanup` on Windows, `close` on POSIX) to unblock `accept`.

## 4. Public API & Signatures
```cpp
namespace slabflux::supplemental {

template <typename SlabAllocator, typename Conduit, typename TimingWheel>
class telemetry_gateway {
public:
    telemetry_gateway(uint16_t port, const SlabAllocator& pool, const Conduit& conduit, const TimingWheel& wheel);
    ~telemetry_gateway();
    void start();
    void stop();
};

} // namespace slabflux::supplemental
```
- **`telemetry_gateway(uint16_t port, const SlabAllocator& pool, const Conduit& conduit, const TimingWheel& wheel)`**: Binds port and `const` references to the observed components.
- **`~telemetry_gateway()`**: Calls `stop()`.
- **`void start()`**: Opens, binds, and listens on the TCP socket and launches the detached background `worker_loop()` thread.
- **`void stop()`**: Clears `is_running_` and closes `server_fd_`.

## 5. Internal Dependencies
None (uses only C++ standard headers and platform socket headers `<winsock2.h>` / `<ws2tcpip.h>` or `<sys/socket.h>`, `<netinet/in.h>`, `<unistd.h>`).
