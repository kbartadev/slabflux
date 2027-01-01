# SlabFlux Sys: Thermal Guard ([`slabflux/sys/thermal_guard.hpp`](../../../include/slabflux/sys/thermal_guard.hpp))

## 1. Architectural Overview
Namespace: `slabflux::sys`

Modern x86 CPUs silently reduce clock frequencies (thermal throttling) when package temperature approaches $T_{j,\max}$, causing sudden, unpredictable latency spikes in deterministic pipelines. Relying on OS `sysfs` thermal zones involves slow file-system traversal and string parsing, and standard C++ applications typically have no pre-flight gate to detect an already-overheating CPU before entering a real-time loop.

`thermal_guard` monitors CPU package temperature directly from hardware Model Specific Registers (`IA32_THERM_STATUS`, MSR `0x19C`) via `/dev/cpu/0/msr`—with a `40.0` °C fail-safe fallback when MSR access is unavailable—to check package temperature against a configurable threshold (default `85` °C) and protect deterministic execution against micro-architectural thermal throttling. By reading `/dev/cpu/0/msr` directly, it bypasses the OS thermal subsystem and `sysfs` string parsing. It is invoked at startup by the runtime ignition manifest (`slabflux/rte/ignition_manifest.hpp` via `thermal_guard::check_safety()`) to abort execution if throttling is imminent, and can also be polled by system health checks via `get_package_temperature()` and `get_status()`.

## 2. Data Structures, Memory Layout & Alignment

### `enum class thermal_status`
| Enumerator | Description |
| :--- | :--- |
| `nominal` | Package temperature is at or below `max_temp_c_`. |
| `throttling_imminent` | Package temperature exceeds `max_temp_c_`. |

### `class thermal_guard`
| Member | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `max_temp_c_` | `int` | `85` | Maximum permitted CPU package temperature in degrees Celsius before reporting `throttling_imminent`. |

## 3. Algorithms, Concurrency & Invariants
- **Direct MSR Temperature Readout (`get_package_temperature()`)**:
  1. Opens `/dev/cpu/0/msr` with `O_RDONLY | O_CLOEXEC`. If `::open` fails (e.g., missing MSR kernel module or insufficient privileges), returns `40.0` °C as a fail-safe fallback.
  2. Reads 8 bytes (`uint64_t therm_status`) at offset `0x19C` (`IA32_THERM_STATUS`) via `::pread`, then closes the file descriptor. On short read / error, returns `40.0`.
  3. Checks bit 31 (`therm_status & (1ULL << 31)`) to confirm the digital readout is valid.
  4. Extracts bits `[22:16]` via `(therm_status >> 16) & 0x7F` as the thermal margin below $T_{j,\max}$ (assumed `100.0` °C) and returns `100.0 - static_cast<double>(margin)`. If bit 31 is unset, returns `40.0`.
- **Threshold Evaluation (`get_status()`)**:
  - Compares `get_package_temperature() > static_cast<double>(max_temp_c_)`. Returns `thermal_status::throttling_imminent` if exceeded, otherwise `thermal_status::nominal`.
- **Ignition Safety Gate (`check_safety()`)**:
  - Instantiates a default `thermal_guard` (`max_temp_c_ = 85`). If `get_status() != thermal_status::nominal`, prints a `[FATAL]` diagnostic to `std::cerr` and terminates the process via `std::abort()`.
- **Fail-Safe Behavior**: Unprivileged or non-MSR environments fall back to `40.0` °C so `check_safety()` does not falsely abort when `/dev/cpu/0/msr` is unavailable.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {

enum class thermal_status {
    nominal,
    throttling_imminent
};

class thermal_guard {
public:
    thermal_guard();
    explicit thermal_guard(int max_temp_c);

    double get_package_temperature() const noexcept;
    thermal_status get_status() const noexcept;
    static void check_safety() noexcept;
};

} // namespace slabflux::sys
```
- **`thermal_guard()`**: Constructs a guard with a conservative default threshold of `85` °C.
- **`explicit thermal_guard(int max_temp_c)`**: Constructs a guard with a custom temperature threshold in °C.
- **`get_package_temperature() const noexcept`**: Reads `IA32_THERM_STATUS` (`0x19C`) from `/dev/cpu/0/msr` and returns the estimated package temperature in °C (or `40.0` on fallback).
- **`get_status() const noexcept`**: Returns `thermal_status::throttling_imminent` if `get_package_temperature() > max_temp_c_`, otherwise `thermal_status::nominal`.
- **`static void check_safety() noexcept`**: Runs a default `thermal_guard` check and calls `std::abort()` if the status is not `nominal`.
