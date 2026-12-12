# nasm (NwOS package)

NASM 3.02, built as a static, freestanding ELF64 executable against musl.

Install from the NwOS shell:

    nw install nasm
    nasm -v

The package installs the assembler at `/bin/nasm`, its BSD-2-Clause license
at `/home/pkg/nasm.LICENSE`, and two small examples under `/home/nasm/`:

    cd /home/nasm
    nasm -f bin hello.asm -o hello.bin
    nasm -f elf64 hello64.asm -o hello64.o
    link hello64.o -o hello64.elf
    hexview hello.bin

Relative paths resolve against the shell's current directory. NASM is not
linked into the kernel; NwOS runs it through the generic native ELF64 loader
and its Linux-compatible syscall layer. The built-in `link` command turns
the resulting `.o` files into runnable `.nwo` or `.elf` programs.

## Building the payload

    MUSL_GCC=/path/to/musl-gcc ./ports/nasm/build.sh

The script configures NASM out of tree, links it statically, strips it and
writes `local/nasm/nasm`. Re-run `python3 tools/gen_packages.py` and rebuild
the ISO to embed the new artifact. The vendored sources live in
`ports/nasm/nasm/`; generated build directories are ignored by Git.
