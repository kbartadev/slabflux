# APT / Debian Packaging (`libslabflux-dev` + `slabflux-meta`)

SlabFlux ships standard Debian/APT packaging split into two binary packages:

- **`libslabflux-dev`** (`Architecture: all`, `Multi-Arch: foreign`): public C++20 headers, `pkg-config`, CMake package config + `slabflux_meta.cmake`, docs, and examples. Depends on `libnuma-dev` and `slabflux-meta`.
- **`slabflux-meta`** (`Architecture: any`, `Multi-Arch: foreign`): the compiled `/usr/bin/slabflux_meta` metadata compiler used for automatic C++ inheritance reflection (`meta_traits<T>`) and `REGISTER_CONTEXT` generation.

## 1. Build the `.deb` Packages

```bash
chmod +x scripts/build_deb.sh debian/rules
./scripts/build_deb.sh dist
```

This produces two packages under `dist/`:

- `dist/libslabflux-dev_1.0.1-1_all.deb`:
  - `/usr/include/slabflux/` — public C++20 headers
  - `/usr/share/pkgconfig/slabflux.pc` — `pkg-config --cflags slabflux`
  - `/usr/share/cmake/slabflux/slabfluxConfig.cmake` — `find_package(slabflux REQUIRED [COMPONENTS meta])`
  - `/usr/share/cmake/slabflux/slabfluxConfigVersion.cmake` — version compatibility check
  - `/usr/share/cmake/slabflux/slabflux_meta.cmake` — `slabflux_generate_meta()` CMake helper
  - `/usr/share/doc/libslabflux-dev/` — `LICENSE.md`, `NOTICE.md`, `README.md`, and `examples/`
- `dist/slabflux-meta_1.0.1-1_<arch>.deb` (e.g. `amd64`, `arm64`):
  - `/usr/bin/slabflux_meta` — compile-time metadata compiler
  - `/usr/share/doc/slabflux-meta/` — `LICENSE.md`, `NOTICE.md`

If `debhelper` is installed, `scripts/build_deb.sh` automatically builds both packages via `debian/rules binary`. Otherwise it compiles `slabflux_meta` and builds both `.deb`s via `dpkg-deb --root-owner-group`.

You can also generate a `.deb` via CMake/CPack:

```bash
cmake -B build -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build --target slabflux_meta
cpack --config build/CPackConfig.cmake -G DEB
```

## 2. Install Locally via APT

Install both packages together (since `libslabflux-dev` depends on `slabflux-meta`):

```bash
sudo apt install ./dist/slabflux-meta_1.0.1-1_$(dpkg --print-architecture).deb \
                 ./dist/libslabflux-dev_1.0.1-1_all.deb
```

Verify installation:

```bash
pkg-config --cflags slabflux
ls /usr/include/slabflux/core/spsc_ring_conduit.hpp
which slabflux_meta
```

## 3. Using `slabflux_meta` in Downstream Projects

### Via CMake (recommended)

```cmake
find_package(slabflux 1.0 REQUIRED COMPONENTS meta)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE slabflux::slabflux)
slabflux_generate_meta(my_app my_app_moc.hpp main.cpp)
```

`slabflux_generate_meta()` runs `/usr/bin/slabflux_meta`, writes `slabflux_generated/my_app_moc.hpp`, and force-includes it (`-include` / `/FI`) when compiling `my_app`.

### Via CLI / `pkg-config`

```bash
slabflux_meta my_app_moc.hpp main.cpp
g++ $(pkg-config --cflags slabflux) -include my_app_moc.hpp main.cpp -o my_app
```

## 4. Publish Your Own APT Repository (Optional)

```bash
ARCH="$(dpkg --print-architecture)"
mkdir -p apt-repo/pool/main "apt-repo/dists/stable/main/binary-all" "apt-repo/dists/stable/main/binary-${ARCH}"
cp dist/libslabflux-dev_1.0.1-1_all.deb "dist/slabflux-meta_1.0.1-1_${ARCH}.deb" apt-repo/pool/main/
cd apt-repo
dpkg-scanpackages --arch all pool/main /dev/null > dists/stable/main/binary-all/Packages
gzip -k -f dists/stable/main/binary-all/Packages
dpkg-scanpackages --arch "${ARCH}" pool/main /dev/null > "dists/stable/main/binary-${ARCH}/Packages"
gzip -k -f "dists/stable/main/binary-${ARCH}/Packages"
apt-ftparchive release dists/stable > dists/stable/Release
# Optional: sign with GPG
gpg --default-key YOUR_KEY_ID -abs -o dists/stable/Release.gpg dists/stable/Release
gpg --default-key YOUR_KEY_ID --clearsign -o dists/stable/InRelease dists/stable/Release
```

Downstream users then add:

```bash
echo "deb [signed-by=/etc/apt/keyrings/slabflux.gpg] https://YOUR_HOST/apt-repo stable main" \
  | sudo tee /etc/apt/sources.list.d/slabflux.list
sudo apt update && sudo apt install libslabflux-dev
```

Because `libslabflux-dev` has a hard `Depends:` on `slabflux-meta`, `apt install libslabflux-dev` always installs both packages (even with `--no-install-recommends`).
