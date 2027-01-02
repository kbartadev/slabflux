#!/usr/bin/env bash
set -euo pipefail

# Ensure Debian-compliant directory/file permissions even under permissive umask (e.g. 0000)
umask 0022

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="1.0.1"
PKG_REV="1"
ARCH="$(dpkg --print-architecture)"
CXX_BIN="${CXX:-g++}"
OUT_DIR="${1:-${ROOT_DIR}/dist}"
STAGE_DIR="$(mktemp -d)"
trap 'rm -rf "${STAGE_DIR}"' EXIT

mkdir -p "${OUT_DIR}"

DEV_DEB="${OUT_DIR}/libslabflux-dev_${VERSION}-${PKG_REV}_all.deb"
META_DEB="${OUT_DIR}/slabflux-meta_${VERSION}-${PKG_REV}_${ARCH}.deb"

if command -v dh >/dev/null 2>&1 && dpkg -s debhelper >/dev/null 2>&1; then
    echo "[slabflux] Building .deb packages via debhelper (debian/rules binary)..."
    (cd "${ROOT_DIR}" \
        && DEB_RULES_REQUIRES_ROOT=no DEB_DESTDIR="${OUT_DIR}" debian/rules clean \
        && DEB_RULES_REQUIRES_ROOT=no DEB_DESTDIR="${OUT_DIR}" debian/rules binary \
        && DEB_RULES_REQUIRES_ROOT=no debian/rules clean)
else
    echo "[slabflux] debhelper not installed; building .deb packages directly via dpkg-deb..."

    # ------------------------------------------------------------------
    # 1. libslabflux-dev (Architecture: all)
    # ------------------------------------------------------------------
    DEV_ROOT="${STAGE_DIR}/libslabflux-dev_${VERSION}-${PKG_REV}_all"
    mkdir -p "${DEV_ROOT}/DEBIAN"
    mkdir -p "${DEV_ROOT}/usr/include"
    mkdir -p "${DEV_ROOT}/usr/share/pkgconfig"
    mkdir -p "${DEV_ROOT}/usr/share/cmake/slabflux"
    mkdir -p "${DEV_ROOT}/usr/share/doc/libslabflux-dev"

    cp -a "${ROOT_DIR}/include/slabflux" "${DEV_ROOT}/usr/include/"
    sed -e 's|@CMAKE_INSTALL_PREFIX@|/usr|g' \
        -e "s|@PROJECT_VERSION@|${VERSION}|g" \
        "${ROOT_DIR}/cmake/slabflux.pc.in" > "${DEV_ROOT}/usr/share/pkgconfig/slabflux.pc"
    install -m 0644 "${ROOT_DIR}/cmake/slabflux_deb_config.cmake" \
        "${DEV_ROOT}/usr/share/cmake/slabflux/slabfluxConfig.cmake"
    sed -e "s|@PROJECT_VERSION@|${VERSION}|g" \
        "${ROOT_DIR}/cmake/slabflux_deb_config_version.cmake.in" \
        > "${DEV_ROOT}/usr/share/cmake/slabflux/slabfluxConfigVersion.cmake"
    install -m 0644 "${ROOT_DIR}/cmake/slabflux_meta.cmake" \
        "${DEV_ROOT}/usr/share/cmake/slabflux/slabflux_meta.cmake"
    cp -a "${ROOT_DIR}/LICENSE.md" "${ROOT_DIR}/NOTICE.md" "${ROOT_DIR}/README.md" \
          "${ROOT_DIR}/examples" "${DEV_ROOT}/usr/share/doc/libslabflux-dev/"

    (cd "${DEV_ROOT}" && find usr -type f -print0 | LC_ALL=C sort -z | xargs -0 md5sum > DEBIAN/md5sums)
    DEV_KB="$(du -sk "${DEV_ROOT}/usr" | awk '{print $1}')"
    cat > "${DEV_ROOT}/DEBIAN/control" <<EOF
Package: libslabflux-dev
Version: ${VERSION}-${PKG_REV}
Section: libdevel
Priority: optional
Architecture: all
Multi-Arch: foreign
Installed-Size: ${DEV_KB}
Maintainer: Kristof Barta <kbartadev@users.noreply.github.com>
Depends: libnuma-dev, slabflux-meta (>= ${VERSION}-${PKG_REV})
Recommends: g++ (>= 12) | clang (>= 16), cmake (>= 3.20), liburing-dev, libdpdk-dev, libxdp-dev, libbpf-dev
Suggests: libsodium-dev
Homepage: https://github.com/kbartadev/slabflux
Description: Deterministic C++20 header-only low-latency execution substrate
 SlabFlux is a zero-allocation-after-ignition C++20 header-only substrate
 providing lock-free SPSC/MPMC conduits, preallocated slab pools,
 hardware-accelerated SHA-256/AES-128-GCM primitives, SIMD HTTP/1.1 parsing,
 and optional io_uring/AF_XDP/DPDK kernel-bypass adapters.
 .
 This package installs the public headers, CMake package configuration
 (including slabflux_meta.cmake), pkg-config metadata, and license notices.
EOF
    chmod 0755 "${DEV_ROOT}/DEBIAN"
    chmod 0644 "${DEV_ROOT}/DEBIAN/control" "${DEV_ROOT}/DEBIAN/md5sums"
    dpkg-deb --root-owner-group --build "${DEV_ROOT}" "${DEV_DEB}"

    # ------------------------------------------------------------------
    # 2. slabflux-meta (Architecture: <host arch>)
    # ------------------------------------------------------------------
    META_ROOT="${STAGE_DIR}/slabflux-meta_${VERSION}-${PKG_REV}_${ARCH}"
    mkdir -p "${META_ROOT}/DEBIAN"
    mkdir -p "${META_ROOT}/usr/bin"
    mkdir -p "${META_ROOT}/usr/share/doc/slabflux-meta"

    "${CXX_BIN}" -std=c++20 -O2 "${ROOT_DIR}/src/compiler/meta_compiler.cpp" \
        -o "${META_ROOT}/usr/bin/slabflux_meta"
    if command -v strip >/dev/null 2>&1; then
        strip --strip-unneeded "${META_ROOT}/usr/bin/slabflux_meta" || true
    fi
    chmod 0755 "${META_ROOT}/usr/bin/slabflux_meta"
    cp -a "${ROOT_DIR}/LICENSE.md" "${ROOT_DIR}/NOTICE.md" "${META_ROOT}/usr/share/doc/slabflux-meta/"

    META_DEPENDS=""
    if command -v dpkg-shlibdeps >/dev/null 2>&1; then
        META_DEPENDS="$(cd "${ROOT_DIR}" && dpkg-shlibdeps -O "${META_ROOT}/usr/bin/slabflux_meta" 2>/dev/null | sed -n 's/^shlibs:Depends=//p' || true)"
    fi
    if [ -z "${META_DEPENDS}" ]; then
        META_DEPENDS="libc6, libstdc++6"
    fi

    (cd "${META_ROOT}" && find usr -type f -print0 | LC_ALL=C sort -z | xargs -0 md5sum > DEBIAN/md5sums)
    META_KB="$(du -sk "${META_ROOT}/usr" | awk '{print $1}')"
    cat > "${META_ROOT}/DEBIAN/control" <<EOF
Package: slabflux-meta
Version: ${VERSION}-${PKG_REV}
Section: devel
Priority: optional
Architecture: ${ARCH}
Multi-Arch: foreign
Installed-Size: ${META_KB}
Maintainer: Kristof Barta <kbartadev@users.noreply.github.com>
Depends: ${META_DEPENDS}
Suggests: libslabflux-dev
Homepage: https://github.com/kbartadev/slabflux
Description: Compile-time metadata compiler for the SlabFlux C++20 substrate
 SlabFlux's deterministic pipeline dispatcher supports automatic compile-time
 C++ inheritance reflection (meta_traits<T>) and REGISTER_CONTEXT generation
 without runtime RTTI or virtual dispatch overhead.
 .
 This package installs the slabflux_meta code-generator binary (/usr/bin/slabflux_meta).
EOF
    chmod 0755 "${META_ROOT}/DEBIAN"
    chmod 0644 "${META_ROOT}/DEBIAN/control" "${META_ROOT}/DEBIAN/md5sums"
    dpkg-deb --root-owner-group --build "${META_ROOT}" "${META_DEB}"
fi

echo "[slabflux] Built: ${DEV_DEB}"
dpkg-deb --info "${DEV_DEB}"
echo "[slabflux] Built: ${META_DEB}"
dpkg-deb --info "${META_DEB}"
