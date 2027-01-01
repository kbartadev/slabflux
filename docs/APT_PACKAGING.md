# APT / Debian Packaging (`libslabflux-dev`)

SlabFlux ships standard Debian/APT packaging for the header-only C++20 library (`libslabflux-dev`, `Architecture: all`).

## 1. Build the `.deb` Package

```bash
chmod +x scripts/build_deb.sh debian/rules
./scripts/build_deb.sh dist
```

This produces `dist/libslabflux-dev_1.0.0-1_all.deb` containing:
- `/usr/include/slabflux/` — public C++20 headers
- `/usr/share/pkgconfig/slabflux.pc` — `pkg-config --cflags slabflux`
- `/usr/share/cmake/slabflux/slabfluxConfig.cmake` — `find_package(slabflux REQUIRED)`
- `/usr/share/doc/libslabflux-dev/` — `LICENSE.md`, `NOTICE.md`, `README.md`, and `examples/`

If `debhelper` is installed, `scripts/build_deb.sh` automatically uses `dpkg-buildpackage -us -uc -b`. Otherwise it falls back cleanly to `dpkg-deb --root-owner-group`.

You can also generate a `.deb` via CMake/CPack:

```bash
cmake -B build -DCMAKE_INSTALL_PREFIX=/usr
cpack --config build/CPackConfig.cmake -G DEB
```

## 2. Install Locally via APT

```bash
sudo apt install ./dist/libslabflux-dev_1.0.0-1_all.deb
```

Verify installation:

```bash
pkg-config --cflags slabflux
ls /usr/include/slabflux/core/spsc_ring_conduit.hpp
```

## 3. Publish Your Own APT Repository (Optional)

```bash
mkdir -p apt-repo/pool/main apt-repo/dists/stable/main/binary-all
cp dist/libslabflux-dev_1.0.0-1_all.deb apt-repo/pool/main/
cd apt-repo
dpkg-scanpackages --arch all pool/main /dev/null > dists/stable/main/binary-all/Packages
gzip -k -f dists/stable/main/binary-all/Packages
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
