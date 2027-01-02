# Build & Test Guide

This guide covers building SlabFlux from source via CMake, running the CTest and standalone sanitizer test suites, using the `slabflux_meta` compile-time metadata compiler, and producing Debian/APT packages.

---

## 1. Prerequisites (Debian / Ubuntu)

### Core Toolchain & Linux Kernel-Bypass Dependencies
```bash
sudo apt-get update
sudo apt-get install -y \
  g++ clang cmake pkg-config \
  libnuma-dev liburing-dev libxdp-dev libbpf-dev \
  libelf-dev libdw-dev libzstd-dev libbz2-dev liblzma-dev zlib1g-dev
```

### Optional Dependencies
| Package | Enables |
| :--- | :--- |
| `libdpdk-dev` | DPDK userspace TCP/IPv4/IPv6 stack and DPDK test targets (`dpdk_*`, `tcp_flow_test`, `quic_engine_test`, etc.) |
| `libsodium-dev` | Optional sodium-backed cryptographic adapters |
| `debhelper dpkg-dev` | Building `.deb` packages via `debian/rules` (`scripts/build_deb.sh` falls back to `dpkg-deb` if absent) |

**Minimum compilers:** GCC 12+ or Clang 16+ (C++20 required); CMake 3.20+.

---

## 2. Full CMake Build & CTest

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
```

### CMake Options & Behavior
- **`-DSLABFLUX_ENABLE_META_COMPILER=ON`** *(default)*: Builds `slabflux_meta` (`src/compiler/meta_compiler.cpp`), `meta_compiler_test`, and runs `slabflux_generate_meta()` on annotated targets. Pass `OFF` to use the pure SFINAE / explicit `using parents` fallback.
- **DPDK auto-detection:** CMake probes `pkg-config` for `libdpdk` (with a `find_library` fallback for `rte_eal` et al.). If `libdpdk-dev` is not installed, `SLABFLUX_HAS_DPDK` defaults to `OFF` and DPDK-only tests are skipped automatically.
- **Targeting specific binaries** (faster iteration than building all examples/benchmarks):
  ```bash
  cmake --build build --target slabflux_meta meta_compiler_test verify_hot_path verify_hft_stack verify_net_exploits -j"$(nproc)"
  ```

### Running the Unified Test Runner
```bash
# Direct GTest execution
./build/tests/all_slabflux

# Bare-metal tuning wrapper (HugePages, ulimit -l, CPU governor, nice -20)
sudo ./scripts/run_tests.sh
```

---

## 3. Standalone Direct Compiler Tests (CI Hot-Path Suites)

These suites compile directly with `g++` or `clang++` without CMake or DPDK (matching [`.github/workflows/ci.yml`](../.github/workflows/ci.yml)):

```bash
# Hot-path verification (Debug/Release + ASan + UBSan)
g++ -std=c++20 -O2 -g -msha -maes -mpclmul -mssse3 -msse4.2 -mavx2 \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -Iinclude tests/core/verify_hot_path.cpp -lpthread -o /tmp/verify_hot_path
/tmp/verify_hot_path

# Hot-path verification (TSan)
g++ -std=c++20 -O2 -g -msha -maes -mpclmul -mssse3 -msse4.2 -mavx2 \
  -fsanitize=thread -fno-omit-frame-pointer \
  -Iinclude tests/core/verify_hot_path.cpp -lpthread -o /tmp/verify_tsan
/tmp/verify_tsan

# HFT stack verification (Limit Order Book, Pre-Trade Risk, ITCH/OUCH, Drop-Copy)
g++ -std=c++20 -O2 -g -Wall -Wextra -Wformat=2 -Wundef \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -Iinclude tests/hft/verify_hft_stack.cpp -o /tmp/verify_hft_stack
/tmp/verify_hft_stack

# Network exploit regression suite (HTTP smuggling, IPv4/IPv6 defrag, TCP/QUIC/TLS)
g++ -std=c++20 -O2 -g -msha -maes -mpclmul -mssse3 -msse4.2 -mavx2 -mrdrnd \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -Iinclude tests/net/verify_net_exploits.cpp -o /tmp/verify_net_exploits
/tmp/verify_net_exploits

# Zero-allocation-after-ignition verification (B06)
mkdir -p slabflux-bench/results
g++ -std=c++20 -O2 -msha -maes -mpclmul -mssse3 -msse4.2 -mavx2 \
  -Iinclude slabflux-bench/workloads/b06_memory/b06_memory.cpp -lpthread -o /tmp/b06_memory
/tmp/b06_memory
```

---

## 4. Building & Using `slabflux_meta` Manually

SlabFlux's compile-time pipeline dispatcher resolves event/handler inheritance hierarchies either via explicit `using parents = slabflux::typelist<...>;` aliases or automatically via `slabflux_meta`.

### Direct CLI Invocation
```bash
# Build the metadata compiler standalone
g++ -std=c++20 -O2 src/compiler/meta_compiler.cpp -o /tmp/slabflux_meta

# Scan project sources & headers to emit reflection traits, then force-include the output
/tmp/slabflux_meta /tmp/app_moc.hpp app.cpp events.hpp handlers.hpp
g++ -std=c++20 -O2 -Iinclude -include /tmp/app_moc.hpp app.cpp -lnuma -lpthread -o /tmp/app
```

### Downstream CMake Integration
Once `libslabflux-dev` and `slabflux-meta` are installed (or installed via `cmake --install build`):
```cmake
find_package(slabflux 1.0 REQUIRED COMPONENTS meta)

add_executable(my_app app.cpp)
target_link_libraries(my_app PRIVATE slabflux::slabflux)
slabflux_generate_meta(my_app my_app_moc.hpp app.cpp events.hpp handlers.hpp)
```

---

## 5. Building & Testing Debian `.deb` Packages

SlabFlux builds two split packages (`libslabflux-dev` has a hard `Depends:` on `slabflux-meta` and `libnuma-dev`):

```bash
# Build libslabflux-dev_1.0.1-1_all.deb and slabflux-meta_1.0.1-1_<arch>.deb into dist/
./scripts/build_deb.sh dist

# Run rootless package verification (metadata, md5sums, packaged examples, slabflux_meta, CMake)
./scripts/test_apt_package.sh

# Install locally via APT
sudo apt install ./dist/slabflux-meta_1.0.1-1_$(dpkg --print-architecture).deb \
                 ./dist/libslabflux-dev_1.0.1-1_all.deb
```

See [APT Packaging (`docs/APT_PACKAGING.md`)](./APT_PACKAGING.md) for CPack DEB generation and signed APT repository hosting.

---

## 6. Troubleshooting

- **`fatal error: numa.h: No such file or directory`:** Install `libnuma-dev` and link with `-lnuma -lpthread` (included automatically by `pkg-config --libs slabflux` and `slabflux::slabflux`).
- **`fatal error: xdp/xsk.h` or `bpf/xsk.h`:** Install `libxdp-dev` and `libbpf-dev`. `include/slabflux/io/xdp_shim.hpp` selects `<xdp/xsk.h>` on modern `libbpf >= 1.0` distros and falls back to `<bpf/xsk.h>` on older distros.
- **DPDK targets skipped (`SlabFlux DPDK: NOT FOUND`):** Install `libdpdk-dev` and re-run `cmake -S . -B build` to enable DPDK network/IO tests.
- **`mmap` / `mlock` warnings in non-root containers:** `hardware_topology.hpp` falls back automatically from 2 MiB HugePages (`MAP_HUGETLB`) to locked pages (`MAP_LOCKED`) and standard pages if `ulimit -l` or HugePages are restricted.
