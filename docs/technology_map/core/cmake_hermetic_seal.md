# SlabFlux Core: Build System & Hermetic Seal ([`CMakeLists.txt`](../../../CMakeLists.txt))

## 1. Architectural Overview
Default C++ build setups omit target-specific SIMD codegen, emit PLT indirection stubs and stack-protector checks on hot paths, and leave kernel-bypass dependencies (`libbpf`, `libxdp`, `libdpdk`, `uring`, `numa`) unconfigured—introducing instruction-cache overhead, runtime symbol-resolution jitter, and inconsistent builds across environments. The root [`CMakeLists.txt`](../../../CMakeLists.txt) (CMake >= 3.20, `project(slabflux VERSION 1.0.0 LANGUAGES CXX)`) defines the top-level build, linkage, and packaging configuration for SlabFlux, configuring it as a C++20 (`CMAKE_CXX_STANDARD 20`, `CMAKE_CXX_STANDARD_REQUIRED ON`, `CMAKE_CXX_EXTENSIONS OFF`) header-only `INTERFACE` library target (`slabflux`, exported as `slabflux::slabflux`). It orchestrates optional metadata compiler generation (`slabflux_meta`) and `ai_system_runner`, enforces architecture-tuned optimization and binary hardening flags (`-march=native -O3`, `-fno-stack-protector -fno-plt`), and configures Linux kernel-bypass and NUMA linkage, CTest suites, installation exports, and `libslabflux-dev` Debian packaging.

## 2. Targets, Options & Build Layout
- **Primary Library Target (`slabflux`):** `add_library(slabflux INTERFACE)` exporting `${CMAKE_CURRENT_SOURCE_DIR}/include` (build) and `include` (install).
- **Meta Compiler (`SLABFLUX_ENABLE_META_COMPILER`, default `ON`):**
  - When `ON`: builds `slabflux_meta` (`src/compiler/meta_compiler.cpp`, `cxx_std_20`) and `meta_compiler_test` (`src/compiler/meta_compiler_test.cpp` linked against `GTest::gtest_main` and `GTest::gtest`, registered with CTest as `MetaCompilerValidation`).
  - When `OFF` (or `cmake/slabflux_meta.cmake` is absent): defines `SLABFLUX_SKIP_META_COMPILER` and defines a fallback `slabflux_generate_meta(TARGET_NAME OUTPUT_HEADER)` function that writes a stub header (`/* SLABFLUX FALLBACK META DUMMY */`) into `${CMAKE_CURRENT_BINARY_DIR}/slabflux_generated`.
- **Downstream & Subdirectory Targets:**
  - `ai_system_runner` (`src/ai_system_runner.cpp`, linked privately against `slabflux`).
  - Conditionally includes `examples/`, `tests/` (`enable_testing()`), and `benchmarks/` subdirectories when their `CMakeLists.txt` files exist.

## 3. Dependencies, Optimization & Hermetic Seal Directives
- **Linux (`!WIN32`):**
  - Uses `PkgConfig` (`PKG_CONFIG_USE_CMAKE_PREFIX_PATH ON`) for required `libbpf`, `libxdp`, `libelf`, `libdw`, `libzstd`, `bzip2`, `liblzma`, `zlib`, and optional `libasm`, `libdwelf`, `libdpdk` (falling back to `/usr/include/dpdk` and `/usr/include/x86_64-linux-gnu/dpdk` with `dpdk`, `rte_eal`, `rte_ethdev`, `rte_mbuf`, `rte_mempool`, `rte_ring`).
  - Links libraries inside `-Wl,--start-group` ... `-Wl,--end-group` along with `uring`, `numa`, `rt`, `pthread`, and `dl`, and defines `SLABFLUX_USE_IO_URING`.
  - Applies `-march=native -O3` to `slabflux` (`INTERFACE`) under GCC and Clang.
- **Windows (`WIN32`):**
  - Excludes `src/io/io_uring_ingress.cpp` and defines `NOMINMAX` and `WIN32_LEAN_AND_MEAN`.
  - Under `MSVC` `Release` builds, enables `/O2 /GL /arch:AVX2 /fp:fast` and `/LTCG`.
- **Hermetic Seal & Binary Hardening:**
  - Appends `-fno-stack-protector -fno-plt` to `CMAKE_CXX_FLAGS`.
  - If both `server_cert.der` and `client_cert.der` exist in the source root, adds `objcopy -I binary -O elf64-x86-64 -B i386` custom commands to produce `server_cert.o` and `client_cert.o`.
  - Contains commented-out placeholders for full static linkage (`-static-libgcc -static-libstdc++ -static`, `BUILD_SHARED_LIBS OFF`).

## 4. Installation, Packaging & Tooling
- **CMake & pkg-config Exports:** Installs `slabflux` as `slabflux::slabflux` (`slabflux_targets.cmake`, `slabflux_config.cmake`, `slabflux_config_version.cmake` under `lib/cmake/slabflux`) and `slabflux.pc` under `share/pkgconfig`.
- **CPack (`DEB`):** Configures `libslabflux-dev` (`Architecture: all`, `Depends: libnuma-dev`, `Recommends: g++ (>= 12) | clang (>= 16), cmake (>= 3.20), liburing-dev, libdpdk-dev, libxdp-dev, libbpf-dev`).
- **Compile Commands:** When `CMAKE_EXPORT_COMPILE_COMMANDS` is enabled, `copy_compile_commands` symlinks `${CMAKE_BINARY_DIR}/compile_commands.json` to `${CMAKE_SOURCE_DIR}/compile_commands.json`.

## 5. Linked Files & Related Docs
- **Build File**: [`CMakeLists.txt`](../../../CMakeLists.txt)
- **Related Docs**: [core.index.md](./core.index.md)
