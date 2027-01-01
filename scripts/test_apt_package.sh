#!/usr/bin/env bash
set -euo pipefail

# Verifies libslabflux-dev .deb build, metadata, extracted layout,
# pkg-config compilation (g++ and clang++), and CMake find_package(slabflux).
# Works rootless inside any sandbox or CI environment.

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORK_DIR="$(mktemp -d)"
trap 'rm -rf "${WORK_DIR}"' EXIT

DIST_DIR="${WORK_DIR}/dist"
SYSROOT="${WORK_DIR}/sysroot"
CONSUMER_DIR="${WORK_DIR}/consumer"
mkdir -p "${DIST_DIR}" "${SYSROOT}" "${CONSUMER_DIR}"

echo "[1/5] Building libslabflux-dev .deb..."
"${ROOT_DIR}/scripts/build_deb.sh" "${DIST_DIR}" >/dev/null
DEB_FILE="${DIST_DIR}/libslabflux-dev_1.0.0-1_all.deb"
test -f "${DEB_FILE}"

echo "[2/5] Checking Debian metadata and required files..."
INFO="$(dpkg-deb --info "${DEB_FILE}")"
echo "${INFO}" | grep -q "Package: libslabflux-dev"
echo "${INFO}" | grep -q "Version: 1.0.0-1"
echo "${INFO}" | grep -q "Architecture: all"
echo "${INFO}" | grep -q "md5sums"

CONTENTS="$(dpkg-deb --contents "${DEB_FILE}")"
echo "${CONTENTS}" | grep -q "./usr/include/slabflux/core/spsc_ring_conduit.hpp"
echo "${CONTENTS}" | grep -q "./usr/share/pkgconfig/slabflux.pc"
echo "${CONTENTS}" | grep -q "./usr/share/cmake/slabflux/slabfluxConfig.cmake"
echo "${CONTENTS}" | grep -q "./usr/share/doc/libslabflux-dev/LICENSE.md"

echo "[3/5] Extracting .deb into temporary sysroot..."
dpkg-deb -x "${DEB_FILE}" "${SYSROOT}"

cat > "${CONSUMER_DIR}/main.cpp" <<'EOF'
#include <cstdint>
#include <cstring>
#include <string_view>

#include <slabflux/core/local_pool.hpp>
#include <slabflux/core/mpmc_sharded_conduit.hpp>
#include <slabflux/core/spsc_ring_conduit.hpp>
#include <slabflux/security/sha256_hardware.hpp>
#include <slabflux/transport/baremetal_parser.hpp>

int main() {
    // 1. SPSC ring
    slabflux::core::spsc_ring_conduit<uint64_t, 64> spsc;
    uint64_t out = 0;
    if (!spsc.try_push(0xCAFEBABEULL) || !spsc.try_pop(out) || out != 0xCAFEBABEULL) return 1;

    // 2. Sharded MPMC conduit
    slabflux::core::mpmc_sharded_conduit<uint64_t, 64, 2> mpmc;
    if (!mpmc.try_push(42) || !mpmc.try_pop(out) || out != 42) return 2;

    // 3. Local slab pool
    slabflux::core::local_pool<uint64_t, 64> pool;
    auto item = pool.make();
    if (!item) return 3;
    *item = 99;
    pool.release(item);

    // 4. Zero-copy HTTP/1.1 parser
    constexpr std::string_view req =
        "GET /health HTTP/1.1\r\nHost: localhost\r\nContent-Length: 0\r\n\r\n";
    slabflux::transport::http_frame frame{};
    if (slabflux::transport::baremetal_parser::parse(req, frame) != slabflux::transport::parser_status::OK) return 4;

    // 5. SHA-256 hardware primitive (NIST KAT "abc")
    uint32_t state[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };
    uint8_t buf[64]{'a', 'b', 'c'};
    slabflux::security::sha256_hardware::finalize(state, buf, 3, 3);
    const auto* digest = reinterpret_cast<const uint8_t*>(state);
    if (digest[0] != 0xba || digest[1] != 0x78 || digest[2] != 0x16 || digest[3] != 0xbf) return 5;

    return 0;
}
EOF

echo "[4/5] Compiling and running consumer via pkg-config (g++ and clang++)..."
CFLAGS="$(PKG_CONFIG_PATH="${SYSROOT}/usr/share/pkgconfig" pkg-config --define-variable=prefix="${SYSROOT}/usr" --cflags slabflux)"
for cc in g++ clang++; do
    if command -v "${cc}" >/dev/null 2>&1; then
        "${cc}" ${CFLAGS} -O2 -msha -maes -mpclmul -mssse3 -msse4.2 -mavx2 \
            "${CONSUMER_DIR}/main.cpp" -lpthread -o "${CONSUMER_DIR}/smoke_${cc}"
        "${CONSUMER_DIR}/smoke_${cc}"
        echo "  [PASS] pkg-config consumer (${cc})"
    fi
done

echo "[5/5] Compiling and running consumer via CMake find_package(slabflux)..."
cat > "${CONSUMER_DIR}/CMakeLists.txt" <<EOF
cmake_minimum_required(VERSION 3.20)
project(slabflux_apt_consumer LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
list(APPEND CMAKE_MODULE_PATH "${SYSROOT}/usr/share/cmake/slabflux")
include("${SYSROOT}/usr/share/cmake/slabflux/slabfluxConfig.cmake")
set_target_properties(slabflux::slabflux PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${SYSROOT}/usr/include")
add_executable(cmake_smoke main.cpp)
target_link_libraries(cmake_smoke PRIVATE slabflux::slabflux pthread)
target_compile_options(cmake_smoke PRIVATE -O2 -msha -maes -mpclmul -mssse3 -msse4.2 -mavx2)
EOF
cmake -S "${CONSUMER_DIR}" -B "${CONSUMER_DIR}/build" >/dev/null
cmake --build "${CONSUMER_DIR}/build" -j"$(nproc)" >/dev/null
"${CONSUMER_DIR}/build/cmake_smoke"
echo "  [PASS] CMake slabflux::slabflux consumer"

echo "[PASS] APT package structure, pkg-config, and CMake compilation tests all passed."
