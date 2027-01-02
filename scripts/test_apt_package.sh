#!/usr/bin/env bash
set -euo pipefail

# Verifies libslabflux-dev + slabflux-meta .deb builds, hard dependency metadata,
# md5sums integrity, extracted layout, packaged example compilation, header-only
# consumer compilation (g++ and clang++), single- and multi-file slabflux_meta
# reflection pipelines, and CMake find_package(slabflux REQUIRED COMPONENTS meta)
# + slabflux_generate_meta().
# Works rootless inside any sandbox or CI environment.

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ARCH="$(dpkg --print-architecture)"
WORK_DIR="$(mktemp -d)"
trap 'rm -rf "${WORK_DIR}"' EXIT

DIST_DIR="${WORK_DIR}/dist"
SYSROOT="${WORK_DIR}/sysroot"
CTRL_DEV="${WORK_DIR}/ctrl_dev"
CTRL_META="${WORK_DIR}/ctrl_meta"
CONSUMER_DIR="${WORK_DIR}/consumer"
mkdir -p "${DIST_DIR}" "${SYSROOT}" "${CTRL_DEV}" "${CTRL_META}" "${CONSUMER_DIR}"

echo "[1/7] Building libslabflux-dev and slabflux-meta .deb packages..."
"${ROOT_DIR}/scripts/build_deb.sh" "${DIST_DIR}" >/dev/null
DEV_DEB="${DIST_DIR}/libslabflux-dev_1.0.1-1_all.deb"
META_DEB="${DIST_DIR}/slabflux-meta_1.0.1-1_${ARCH}.deb"
test -f "${DEV_DEB}"
test -f "${META_DEB}"

echo "[2/7] Checking Debian metadata, hard Depends, and required files..."
DEV_INFO="$(dpkg-deb --info "${DEV_DEB}")"
grep -q "Package: libslabflux-dev" <<<"${DEV_INFO}"
grep -q "Version: 1.0.1-1" <<<"${DEV_INFO}"
grep -q "Architecture: all" <<<"${DEV_INFO}"
grep -q "Multi-Arch: foreign" <<<"${DEV_INFO}"
grep -q "md5sums" <<<"${DEV_INFO}"

DEV_DEPENDS="$(dpkg-deb --field "${DEV_DEB}" Depends)"
grep -q "libnuma-dev" <<<"${DEV_DEPENDS}"
grep -q "slabflux-meta (>= 1.0.1-1)" <<<"${DEV_DEPENDS}"

DEV_RECOMMENDS="$(dpkg-deb --field "${DEV_DEB}" Recommends)"
if grep -q "slabflux-meta" <<<"${DEV_RECOMMENDS}"; then
    echo "  [FAIL] slabflux-meta should be in Depends, not duplicated in Recommends"
    exit 1
fi

DEV_CONTENTS="$(dpkg-deb --contents "${DEV_DEB}")"
grep -q "./usr/include/slabflux/core/spsc_ring_conduit.hpp" <<<"${DEV_CONTENTS}"
grep -q "./usr/include/slabflux/core/pipeline.hpp" <<<"${DEV_CONTENTS}"
grep -q "./usr/share/pkgconfig/slabflux.pc" <<<"${DEV_CONTENTS}"
grep -q "./usr/share/cmake/slabflux/slabfluxConfig.cmake" <<<"${DEV_CONTENTS}"
grep -q "./usr/share/cmake/slabflux/slabfluxConfigVersion.cmake" <<<"${DEV_CONTENTS}"
grep -q "./usr/share/cmake/slabflux/slabflux_meta.cmake" <<<"${DEV_CONTENTS}"
grep -q "./usr/share/doc/libslabflux-dev/LICENSE.md" <<<"${DEV_CONTENTS}"

META_INFO="$(dpkg-deb --info "${META_DEB}")"
META_VERSION="$(dpkg-deb --field "${META_DEB}" Version)"
META_DEPENDS="$(dpkg-deb --field "${META_DEB}" Depends)"
grep -q "Package: slabflux-meta" <<<"${META_INFO}"
grep -q "Version: 1.0.1-1" <<<"${META_INFO}"
grep -q "Architecture: ${ARCH}" <<<"${META_INFO}"
grep -q "Multi-Arch: foreign" <<<"${META_INFO}"
grep -q "md5sums" <<<"${META_INFO}"
grep -q "libc6" <<<"${META_DEPENDS}"
grep -q "libstdc++6" <<<"${META_DEPENDS}"
dpkg --compare-versions "${META_VERSION}" ge "1.0.1-1"

META_CONTENTS="$(dpkg-deb --contents "${META_DEB}")"
grep -q "./usr/bin/slabflux_meta" <<<"${META_CONTENTS}"
grep -q "./usr/share/doc/slabflux-meta/LICENSE.md" <<<"${META_CONTENTS}"

echo "[3/7] Extracting both .deb packages and verifying md5sums..."
dpkg-deb -x "${DEV_DEB}" "${SYSROOT}"
dpkg-deb -x "${META_DEB}" "${SYSROOT}"
dpkg-deb -e "${DEV_DEB}" "${CTRL_DEV}"
dpkg-deb -e "${META_DEB}" "${CTRL_META}"
(cd "${SYSROOT}" && md5sum -c --quiet "${CTRL_DEV}/md5sums" && md5sum -c --quiet "${CTRL_META}/md5sums")
test -x "${SYSROOT}/usr/bin/slabflux_meta"
echo "  [PASS] All packaged files extracted and md5sums verified"

cat > "${CONSUMER_DIR}/main.cpp" <<'EOF'
#include <cstdint>
#include <cstring>
#include <string_view>

#if __has_include(<numa.h>)
#include <slabflux/core/local_pool.hpp>
#include <slabflux/core/mpmc_sharded_conduit.hpp>
#define SLABFLUX_TEST_HAS_NUMA 1
#endif
#include <slabflux/core/spsc_ring_conduit.hpp>
#include <slabflux/security/aes_gcm_hardware.hpp>
#include <slabflux/security/sha256_hardware.hpp>
#include <slabflux/transport/baremetal_parser.hpp>

int main() {
    // 1. SPSC ring
    slabflux::core::spsc_ring_conduit<uint64_t, 64> spsc;
    uint64_t out = 0;
    if (!spsc.try_push(0xCAFEBABEULL) || !spsc.try_pop(out) || out != 0xCAFEBABEULL) return 1;

#ifdef SLABFLUX_TEST_HAS_NUMA
    // 2. Sharded MPMC conduit (requires libnuma-dev)
    slabflux::core::mpmc_sharded_conduit<uint64_t, 64, 2> mpmc;
    if (!mpmc.try_push(42) || !mpmc.try_pop(out) || out != 42) return 2;

    // 3. Local slab pool (requires libnuma-dev)
    slabflux::core::local_pool<uint64_t, 64> pool;
    auto item = pool.make();
    if (!item) return 3;
    *item = 99;
    pool.release(item);
#endif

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

    // 6. Hardware AES-128-GCM round-trip
    uint8_t key[16]{};
    uint8_t iv[12]{};
    char pt[32]{'S', 'L', 'A', 'B', 'F', 'L', 'U', 'X'};
    char ct[32 + 16]{};
    std::memcpy(ct, pt, 32);
    slabflux::security::aes_gcm_hardware::key_table kt{};
    slabflux::security::aes_gcm_hardware::init_key_table(key, kt);
    slabflux::security::aes_gcm_hardware::encrypt_in_place(kt, iv, 1, ct, 32);
    if (slabflux::security::aes_gcm_hardware::decrypt_in_place(kt, iv, 1, ct, 32 + 16) != 32) return 6;
    if (std::memcmp(ct, pt, 32) != 0) return 7;

    return 0;
}
EOF

echo "[4/7] Compiling and running packaged header-only consumer (g++ and clang++)..."
HAS_NUMA=0
if [ -f /usr/include/numa.h ]; then HAS_NUMA=1; fi
HAS_URING=0
if [ -f /usr/include/liburing.h ]; then HAS_URING=1; fi

if command -v pkg-config >/dev/null 2>&1; then
    CFLAGS="$(PKG_CONFIG_PATH="${SYSROOT}/usr/share/pkgconfig" pkg-config --define-variable=prefix="${SYSROOT}/usr" --cflags slabflux)"
    LIBS="$(PKG_CONFIG_PATH="${SYSROOT}/usr/share/pkgconfig" pkg-config --define-variable=prefix="${SYSROOT}/usr" --libs slabflux)"
else
    echo "  [INFO] pkg-config not installed; deriving flags directly from slabflux.pc"
    grep -q "^Cflags: -I\${includedir} -std=c++20" "${SYSROOT}/usr/share/pkgconfig/slabflux.pc"
    grep -q "^Libs: -lnuma -lpthread" "${SYSROOT}/usr/share/pkgconfig/slabflux.pc"
    CFLAGS="-I${SYSROOT}/usr/include -std=c++20"
    if [ "${HAS_NUMA}" -eq 1 ]; then
        LIBS="-lnuma -lpthread"
    else
        LIBS="-lpthread"
    fi
fi

for cc in g++ clang++; do
    if command -v "${cc}" >/dev/null 2>&1; then
        "${cc}" ${CFLAGS} -O2 -msha -maes -mpclmul -mssse3 -msse4.2 -mavx2 \
            "${CONSUMER_DIR}/main.cpp" ${LIBS} -o "${CONSUMER_DIR}/smoke_${cc}"
        "${CONSUMER_DIR}/smoke_${cc}"
        echo "  [PASS] header-only consumer (${cc})"
    fi
done

echo "[5/7] Compiling packaged example sources strictly against extracted sysroot..."
PKG_EX_DIR="${SYSROOT}/usr/share/doc/libslabflux-dev/examples"

# Standalone examples (require only libslabflux-dev + C++20 compiler)
STANDALONE_EXAMPLES=(
    "03_resilience_and_control/01_backpressure_drops.cpp"
    "06_classes/error_arbiter.cpp"
    "07_hft_and_simd/01_hft_itch_lob_ouch_pipeline.cpp"
    "07_hft_and_simd/02_fix_order_codec.cpp"
    "07_hft_and_simd/03_baremetal_http_parser.cpp"
    "07_hft_and_simd/04_hardware_aes_gcm_sha256.cpp"
    "07_hft_and_simd/05_baremetal_http_server.cpp"
    "08_gaming_ai_and_dist/01_deterministic_ai_and_math.cpp"
    "08_gaming_ai_and_dist/02_distributed_causal_saga.cpp"
    "09_automation_io_and_cluster/01_industrial_automation_tensor_signal.cpp"
)

# Examples that additionally require libnuma-dev (in Depends of libslabflux-dev)
NUMA_EXAMPLES=(
    "01_core_patterns/02_cxx20_concepts.cpp"
    "02_concurrency_and_routing/01_lockfree_spsc_bus.cpp"
    "02_concurrency_and_routing/03_sharding.cpp"
    "03_resilience_and_control/02_heartbeat_timeouts.cpp"
    "03_resilience_and_control/03_graceful_drain.cpp"
    "04_showcase/01_deterministic_network_routing.cpp"
    "04_showcase/02_zero_allocation_hotpath.cpp"
    "04_showcase/03_compile_time_tag_demuxing.cpp"
    "05_system_stress_audits/01_hft_benchmark.cpp"
)

# Examples that additionally require liburing-dev (in Recommends of libslabflux-dev)
URING_EXAMPLES=(
    "01_core_patterns/01_cascading_pipeline.cpp"
    "02_concurrency_and_routing/02_fan_in_polling.cpp"
    "03_resilience_and_control/04_cache_line_isolation.cpp"
    "04_showcase/04_autonomous_drone_ecs.cpp"
    "04_showcase/05_ultimate_logic_synthetis.cpp"
    "04_showcase/06_bimodal_hft_integration.cpp"
    "05_system_stress_audits/02_bridge_sync_benchmark.cpp"
    "08_gaming_ai_and_dist/03_game_tick_telemetry_and_stack_guard.cpp"
    "09_automation_io_and_cluster/02_cluster_causal_mesh_and_wal.cpp"
)

EXAMPLES_TO_COMPILE=("${STANDALONE_EXAMPLES[@]}")
if [ "${HAS_NUMA}" -eq 1 ]; then
    EXAMPLES_TO_COMPILE+=("${NUMA_EXAMPLES[@]}")
    if [ "${HAS_URING}" -eq 1 ]; then
        EXAMPLES_TO_COMPILE+=("${URING_EXAMPLES[@]}")
    fi
fi

EX_COMPILED=0
for rel in "${EXAMPLES_TO_COMPILE[@]}"; do
    src="${PKG_EX_DIR}/${rel}"
    test -f "${src}"
    bin="${CONSUMER_DIR}/ex_${EX_COMPILED}"
    EXTRA_LIBS="${LIBS}"
    if [ "${HAS_URING}" -eq 1 ]; then EXTRA_LIBS="${EXTRA_LIBS} -luring"; fi
    g++ ${CFLAGS} -O2 -msha -maes -mpclmul -mssse3 -msse4.2 -mavx2 \
        "${src}" ${EXTRA_LIBS} -o "${bin}"
    EX_COMPILED=$((EX_COMPILED + 1))
done
echo "  [PASS] Compiled ${EX_COMPILED} packaged examples from .deb (numa=${HAS_NUMA}, uring=${HAS_URING})"

# Execute fast self-contained packaged examples to verify runtime correctness
for rel in \
    "06_classes/error_arbiter.cpp" \
    "07_hft_and_simd/01_hft_itch_lob_ouch_pipeline.cpp" \
    "07_hft_and_simd/02_fix_order_codec.cpp" \
    "07_hft_and_simd/03_baremetal_http_parser.cpp" \
    "07_hft_and_simd/04_hardware_aes_gcm_sha256.cpp" \
    "08_gaming_ai_and_dist/01_deterministic_ai_and_math.cpp" \
    "08_gaming_ai_and_dist/02_distributed_causal_saga.cpp" \
    "09_automation_io_and_cluster/01_industrial_automation_tensor_signal.cpp"; do
    g++ ${CFLAGS} -O2 -msha -maes -mpclmul -mssse3 -msse4.2 -mavx2 \
        "${PKG_EX_DIR}/${rel}" ${LIBS} -o "${CONSUMER_DIR}/ex_run"
    "${CONSUMER_DIR}/ex_run" >/dev/null
done
echo "  [PASS] Executed 8 packaged examples cleanly"

echo "[6/7] Testing packaged slabflux_meta compiler (single-file + multi-file diamond inheritance)..."
# 6a. Single-file linear inheritance + multi-context reflection
cat > "${CONSUMER_DIR}/meta_main.cpp" <<'EOF'
#include <type_traits>
#include <slabflux/core/pipeline.hpp>
#include <slabflux/pipeline/context_vault.hpp>

struct PureCtx { int sequence = 0; };
struct AuxCtx { int tag = 0; };

struct PureRoot { virtual ~PureRoot() = default; };
struct PureMid : public virtual PureRoot {};
struct PureLeaf : public virtual PureMid {};

REGISTER_CONTEXT(PureRoot, PureCtx);
REGISTER_CONTEXT(PureMid, PureCtx);
REGISTER_CONTEXT(PureLeaf, PureCtx, AuxCtx);

struct HndPureRoot {
    void on(PureRoot&, PureCtx& ctx) { ctx.sequence = (ctx.sequence * 10) + 1; }
};
struct HndPureMid : public virtual HndPureRoot {
    void on(PureMid&, PureCtx& ctx) { ctx.sequence = (ctx.sequence * 10) + 2; }
};
struct HndPureLeaf : public virtual HndPureMid {
    void on(PureLeaf&, PureCtx& ctx) { ctx.sequence = (ctx.sequence * 10) + 3; }
};

EXPECT_INHERITANCE(PureRoot);
EXPECT_INHERITANCE(PureMid, PureRoot);
EXPECT_INHERITANCE(PureLeaf, PureMid);
EXPECT_INHERITANCE(HndPureMid, HndPureRoot);
EXPECT_INHERITANCE(HndPureLeaf, HndPureMid);

// Verify slabflux_meta emitted reflection::context_association<T>::context_type
static_assert(
    std::is_same_v<
        ::slabflux::reflection::context_association<PureLeaf>::context_type,
        ::slabflux::typelist<PureCtx, AuxCtx>
    >,
    "reflection::context_association<PureLeaf>::context_type mismatch"
);

int main() {
    PureCtx ctx;
    slabflux::core::pipeline<HndPureLeaf> dispatcher(HndPureLeaf{});
    PureLeaf ev;
    dispatcher.dispatch(ctx, ev);
    return ctx.sequence == 123 ? 0 : 1;
}
EOF

# Negative check: without slabflux_meta MOC, EXPECT_INHERITANCE must fail
if g++ ${CFLAGS} -fsyntax-only "${CONSUMER_DIR}/meta_main.cpp" >/dev/null 2>&1; then
    echo "  [FAIL] Expected meta_main.cpp to fail without slabflux_meta MOC"
    exit 1
fi
"${SYSROOT}/usr/bin/slabflux_meta" "${CONSUMER_DIR}/meta_main_moc.hpp" "${CONSUMER_DIR}/meta_main.cpp" >/dev/null
test -f "${CONSUMER_DIR}/meta_main_moc.hpp"
for cc in g++ clang++; do
    if command -v "${cc}" >/dev/null 2>&1; then
        "${cc}" ${CFLAGS} -O2 -include "${CONSUMER_DIR}/meta_main_moc.hpp" \
            "${CONSUMER_DIR}/meta_main.cpp" -o "${CONSUMER_DIR}/meta_smoke_${cc}"
        "${CONSUMER_DIR}/meta_smoke_${cc}"
        echo "  [PASS] slabflux_meta single-file pipeline (${cc})"
    fi
done

# 6b. Multi-file project: separate headers + namespaces + diamond inheritance
mkdir -p "${CONSUMER_DIR}/multifile"
cat > "${CONSUMER_DIR}/multifile/events.hpp" <<'EOF'
#pragma once
#include <slabflux/pipeline/context_vault.hpp>

namespace app::ev {
    struct TraceCtx { int trace = 0; };
    struct DiaRoot { virtual ~DiaRoot() = default; };
    struct DiaLeft : public virtual DiaRoot {};
    struct DiaRight : public virtual DiaRoot {};
    struct DiaLeaf : public DiaLeft, public DiaRight {};
}

REGISTER_CONTEXT(app::ev::DiaRoot, app::ev::TraceCtx);
REGISTER_CONTEXT(app::ev::DiaLeft, app::ev::TraceCtx);
REGISTER_CONTEXT(app::ev::DiaRight, app::ev::TraceCtx);
REGISTER_CONTEXT(app::ev::DiaLeaf, app::ev::TraceCtx);
EOF

cat > "${CONSUMER_DIR}/multifile/handlers.hpp" <<'EOF'
#pragma once
#include <slabflux/core/pipeline.hpp>
#include "events.hpp"

namespace app::hnd {
    struct HRoot {
        using priority = slabflux::priority<10>;
        void on(app::ev::DiaRoot&, app::ev::TraceCtx& ctx) { ctx.trace = ctx.trace * 10 + 1; }
    };
    struct HLeft : public virtual HRoot {
        using priority = slabflux::priority<20>;
        void on(app::ev::DiaLeft&, app::ev::TraceCtx& ctx) { ctx.trace = ctx.trace * 10 + 2; }
    };
    struct HRight : public virtual HRoot {
        using priority = slabflux::priority<30>;
        void on(app::ev::DiaRight&, app::ev::TraceCtx& ctx) { ctx.trace = ctx.trace * 10 + 3; }
    };
    struct HLeaf : public HLeft, public HRight {
        using priority = slabflux::priority<40>;
        void on(app::ev::DiaLeaf&, app::ev::TraceCtx& ctx) { ctx.trace = ctx.trace * 10 + 4; }
    };
}
EOF

cat > "${CONSUMER_DIR}/multifile/app.cpp" <<'EOF'
#include "events.hpp"
#include "handlers.hpp"

EXPECT_INHERITANCE(app::ev::DiaRoot);
EXPECT_INHERITANCE(app::ev::DiaLeft, app::ev::DiaRoot);
EXPECT_INHERITANCE(app::ev::DiaRight, app::ev::DiaRoot);
EXPECT_INHERITANCE(app::ev::DiaLeaf, app::ev::DiaLeft, app::ev::DiaRight);
EXPECT_INHERITANCE(app::hnd::HLeaf, app::hnd::HLeft, app::hnd::HRight);

int main() {
    app::ev::TraceCtx ctx;
    slabflux::core::pipeline<app::hnd::HLeaf> dispatcher(app::hnd::HLeaf{});
    app::ev::DiaLeaf ev;
    dispatcher.dispatch(ctx, ev);
    // Diamond topological unroll: Root(1) -> Left(2) -> Right(3) -> Leaf(4)
    return ctx.trace == 1234 ? 0 : 1;
}
EOF

if g++ ${CFLAGS} -I"${CONSUMER_DIR}/multifile" -fsyntax-only "${CONSUMER_DIR}/multifile/app.cpp" >/dev/null 2>&1; then
    echo "  [FAIL] Expected multifile/app.cpp to fail without slabflux_meta MOC"
    exit 1
fi
"${SYSROOT}/usr/bin/slabflux_meta" "${CONSUMER_DIR}/multifile/app_moc.hpp" \
    "${CONSUMER_DIR}/multifile/app.cpp" \
    "${CONSUMER_DIR}/multifile/handlers.hpp" \
    "${CONSUMER_DIR}/multifile/events.hpp" >/dev/null
for cc in g++ clang++; do
    if command -v "${cc}" >/dev/null 2>&1; then
        "${cc}" ${CFLAGS} -O2 -I"${CONSUMER_DIR}/multifile" \
            -include "${CONSUMER_DIR}/multifile/app_moc.hpp" \
            "${CONSUMER_DIR}/multifile/app.cpp" -o "${CONSUMER_DIR}/multifile/app_${cc}"
        "${CONSUMER_DIR}/multifile/app_${cc}"
        echo "  [PASS] slabflux_meta multi-file diamond inheritance (${cc})"
    fi
done

echo "[7/7] Testing CMake find_package(slabflux REQUIRED COMPONENTS meta) + slabflux_generate_meta()..."
if command -v cmake >/dev/null 2>&1; then
    cat > "${CONSUMER_DIR}/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.20)
project(slabflux_apt_consumer LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(slabflux 1.0 REQUIRED COMPONENTS meta)

add_executable(cmake_smoke main.cpp)
target_link_libraries(cmake_smoke PRIVATE slabflux::slabflux)
target_compile_options(cmake_smoke PRIVATE -O2 -msha -maes -mpclmul -mssse3 -msse4.2 -mavx2)

add_executable(cmake_meta_smoke meta_main.cpp)
target_link_libraries(cmake_meta_smoke PRIVATE slabflux::slabflux)
target_compile_options(cmake_meta_smoke PRIVATE -O2)
slabflux_generate_meta(cmake_meta_smoke cmake_meta_smoke_moc.hpp meta_main.cpp)

add_executable(cmake_multifile_smoke multifile/app.cpp)
target_include_directories(cmake_multifile_smoke PRIVATE multifile)
target_link_libraries(cmake_multifile_smoke PRIVATE slabflux::slabflux)
target_compile_options(cmake_multifile_smoke PRIVATE -O2)
slabflux_generate_meta(cmake_multifile_smoke cmake_multifile_moc.hpp
    multifile/app.cpp multifile/handlers.hpp multifile/events.hpp)
EOF
    cmake -S "${CONSUMER_DIR}" -B "${CONSUMER_DIR}/build" \
        -DCMAKE_PREFIX_PATH="${SYSROOT}/usr" >/dev/null
    cmake --build "${CONSUMER_DIR}/build" -j"$(nproc)" >/dev/null
    "${CONSUMER_DIR}/build/cmake_smoke"
    "${CONSUMER_DIR}/build/cmake_meta_smoke"
    "${CONSUMER_DIR}/build/cmake_multifile_smoke"
    echo "  [PASS] CMake slabflux::slabflux + slabflux::meta + slabflux_generate_meta() (single + multi-file)"
else
    echo "  [SKIP] cmake not installed in this environment (verified in GitHub Actions apt-package.yml)"
fi

echo "[PASS] APT package metadata, hard Depends, packaged examples, slabflux_meta, and consumer tests all passed."
