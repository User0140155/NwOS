# NASM port

This directory vendors NASM 3.02 (`nasm/`) and builds it as a static,
Linux-compatible ELF64 payload for NwOS. NASM is **not** linked into the
kernel: the kernel provides only the generic static-ELF64 loader and the
syscall layer, and the assembled binary is installed as a `local/` package.

## Build

```sh
MUSL_GCC=/path/to/musl-gcc ./ports/nasm/build.sh
python3 tools/gen_packages.py
make -j"$(nproc)"
make iso
```

`build.sh` configures NASM out of tree, links it statically with musl,
strips it and writes `local/nasm/nasm`. The NwOS package installs it as
`/bin/nasm` and copies the BSD-2-Clause license to
`/home/pkg/nasm.LICENSE`.

## Runtime notes

- Relative paths resolve against the shell's current directory.
- `nasm -v`, `nasm -f bin file.asm -o file.bin` and
  `nasm -f elf64 file.asm -o file.o` are verified in QEMU.
- Generated build directories and NASM-generated Makefiles/config headers
  are ignored by Git; the official `configure` and `config/config.h.in`
  remain in the vendored tree.

## License

NASM is distributed under the BSD 2-Clause license. See
`nasm/LICENSE` (and the copy installed by the package).
