# Installation

This guide covers building NwOS from source, preparing the disk image, and running it in QEMU.

## 1. Requirements

Build host: Linux (Ubuntu/Debian/WSL2 recommended), x86-64.

Install dependencies:

```bash
sudo apt update
sudo apt install clang lld nasm python3 make coreutils file \
  xorriso grub-common grub-pc-bin grub-efi-amd64-bin \
  dosfstools mtools qemu-system-x86
```

Notes:
- `nasm` here is the host assembler used to build the OS (not the NwOS port).
- `python3` is used by build scripts (`tools/gen_packages.py`, `tools/gen_rootfs.py`, etc.).

## 2. Get the source

```bash
git clone https://github.com/User0140155/NwOS.git
cd NwOS
```

If you use a fork, clone your fork URL instead.

## 3. Build the OS / ISO

From the project root:

```bash
make clean
make -j"$(nproc)"
```

This builds the kernel/ELF and generates `NwOS.iso` (GRUB2 Multiboot2 image for BIOS and x86-64 UEFI).

Useful targets:

```bash
make            # build
make iso        # (re)build ISO
make clean      # clean build artifacts
```

## 4. Create a virtual disk (for install/filesystem tests)

`run.sh` creates a 10 MB raw disk automatically if it is missing:

```bash
./run.sh
```

To create it manually:

```bash
mkdir -p img
qemu-img create -f raw img/disk.img 10M
```

The installer can install NwOS onto this disk from the booted ISO (see `Run.md`).

## 5. Regenerate root filesystem data (when needed)

The built-in root filesystem image is generated from `sys/rootfs/` into `sys/kernel/rootfs_data.h`.

Regenerate it with:

```bash
python3 tools/gen_rootfs.py
```

Run this after adding/changing files under `sys/rootfs/`, then rebuild:

```bash
python3 tools/gen_rootfs.py
make -j"$(nproc)"
```

## 6. Run in QEMU

The simplest way:

```bash
./run.sh
```

`run.sh` boots `NwOS.iso` with a virtual disk attached (`img/disk.img`).

Manual equivalent:

```bash
qemu-system-x86_64 \
  -boot d \
  -cdrom NwOS.iso \
  -m 192M \
  -nic user,model=e1000 \
  -audiodev sdl,id=snd0 \
  -device intel-hda \
  -device hda-duplex,audiodev=snd0 \
  -drive file=img/disk.img,format=raw,if=ide,index=0 \
  -display sdl,grab-mod=rctrl
```

Notes:
- The default script uses QEMU's legacy BIOS path (`-boot d`). For UEFI testing, use an OVMF firmware image.
- The ISO contains the local package repository; no network is required for `nw install ...` inside NwOS.

## 7. Packages and port source trees

### Local packages (already in the repo)

Package payloads/sources used by the NwOS package manager live in `local/`:

- `local/<name>/package.conf` + payload/source files, or
- `local/<name>.nw`

During build, `tools/gen_packages.py` scans `local/` and generates `sys/kernel/packages_data.h` (the Makefile runs it).

Examples already present: `local/nasm/`, `local/python/`, `local/cmatrix/`.

This means a normal OS build works after `git clone` without fetching third-party port sources.

### Upstream port sources (optional, for rebuilding ports)

The upstream source trees for some ports are intentionally **not tracked** in git (they are listed in `.gitignore`) because they are large. They are only needed if you want to rebuild those ports yourself.

Place them in these exact directories:

- `ports/cmatrix/matrixcode/`
- `ports/nasm/nasm/`
- `ports/python/cpython/`

Example (clone upstream sources into the expected locations):

```bash
# cmatrix
git clone https://github.com/abishekvashok/cmatrix.git ports/cmatrix/matrixcode

# NASM
git clone https://github.com/netwide-assembler/nasm.git ports/nasm/nasm

# CPython
git clone https://github.com/python/cpython.git ports/python/cpython
```

Tips:
- Use `--depth 1` if you only need sources and want a smaller download.
- If you need a specific version, checkout the tag/commit used by the port before building.
- Keep the upstream license files intact; see `THIRD_PARTY_LICENSES.md`.

After placing sources, use the corresponding port build scripts (for example `ports/nasm/build.sh`, `ports/python/build.sh`) and then regenerate packages / rebuild the ISO as needed. The built payloads are typically copied into `local/<pkg>/` for packaging.
