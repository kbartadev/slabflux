#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="1.0.0"
PKG_REV="1"
OUT_DIR="${1:-${ROOT_DIR}/dist}"
STAGE_DIR="$(mktemp -d)"
trap 'rm -rf "${STAGE_DIR}"' EXIT

mkdir -p "${OUT_DIR}"

if command -v dh >/dev/null 2>&1 && dpkg -s debhelper >/dev/null 2>&1; then
    echo "[slabflux] Building .deb via debhelper (debian/rules binary)..."
    (cd "${ROOT_DIR}" && DEB_RULES_REQUIRES_ROOT=no DEB_DESTDIR="${OUT_DIR}" debian/rules clean && DEB_RULES_REQUIRES_ROOT=no DEB_DESTDIR="${OUT_DIR}" debian/rules binary && DEB_RULES_REQUIRES_ROOT=no debian/rules clean)
else
    echo "[slabflux] debhelper not installed; building .deb directly via dpkg-deb..."
    PKG_ROOT="${STAGE_DIR}/libslabflux-dev_${VERSION}-${PKG_REV}_all"
    mkdir -p "${PKG_ROOT}/DEBIAN"
    mkdir -p "${PKG_ROOT}/usr/include"
    mkdir -p "${PKG_ROOT}/usr/share/pkgconfig"
    mkdir -p "${PKG_ROOT}/usr/share/doc/libslabflux-dev"

    cp -a "${ROOT_DIR}/include/slabflux" "${PKG_ROOT}/usr/include/"
    sed -e 's|@CMAKE_INSTALL_PREFIX@|/usr|g' \
        -e "s|@PROJECT_VERSION@|${VERSION}|g" \
        "${ROOT_DIR}/cmake/slabflux.pc.in" > "${PKG_ROOT}/usr/share/pkgconfig/slabflux.pc"
    mkdir -p "${PKG_ROOT}/usr/share/cmake/slabflux"
    printf '%s\n' \
      'add_library(slabflux::slabflux INTERFACE IMPORTED)' \
      'set_target_properties(slabflux::slabflux PROPERTIES' \
      '  INTERFACE_INCLUDE_DIRECTORIES "/usr/include"' \
      '  INTERFACE_COMPILE_FEATURES "cxx_std_20"' \
      ')' \
      > "${PKG_ROOT}/usr/share/cmake/slabflux/slabfluxConfig.cmake"
    cp -a "${ROOT_DIR}/LICENSE.md" "${ROOT_DIR}/NOTICE.md" "${ROOT_DIR}/README.md" \
          "${ROOT_DIR}/examples" "${PKG_ROOT}/usr/share/doc/libslabflux-dev/"

    INSTALLED_KB="$(du -sk "${PKG_ROOT}/usr" | awk '{print $1}')"
    cat > "${PKG_ROOT}/DEBIAN/control" <<EOF
Package: libslabflux-dev
Version: ${VERSION}-${PKG_REV}
Section: libdevel
Priority: optional
Architecture: all
Multi-Arch: foreign
Installed-Size: ${INSTALLED_KB}
Maintainer: Kristof Barta <kbartadev@users.noreply.github.com>
Depends: libnuma-dev
Recommends: g++ (>= 12) | clang (>= 16), cmake (>= 3.20), liburing-dev, libdpdk-dev, libxdp-dev, libbpf-dev
Suggests: libsodium-dev
Homepage: https://github.com/kbartadev/slabflux
Description: Deterministic C++20 header-only low-latency execution substrate
 SlabFlux is a zero-allocation-after-ignition C++20 header-only substrate
 providing lock-free SPSC/MPMC conduits, preallocated slab pools,
 hardware-accelerated SHA-256/AES-128-GCM primitives, SIMD HTTP/1.1 parsing,
 and optional io_uring/AF_XDP/DPDK kernel-bypass adapters.
EOF
    dpkg-deb --root-owner-group --build "${PKG_ROOT}" "${OUT_DIR}/libslabflux-dev_${VERSION}-${PKG_REV}_all.deb"
fi

echo "[slabflux] Built: ${OUT_DIR}/libslabflux-dev_${VERSION}-${PKG_REV}_all.deb"
dpkg-deb --info "${OUT_DIR}/libslabflux-dev_${VERSION}-${PKG_REV}_all.deb"
