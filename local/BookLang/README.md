# BookLang

A compact language reference for NwOS. It covers the two toolchains that ship
as installable packages:

- **NASM** - the Netwide Assembler, used for 16-bit boot sectors and 64-bit
  Linux-compatible ELF programs.
- **Python** - the NwOS Python 3 subset runtime, used for scripts and quick
  experiments.

This package contains documentation only. It does not install a compiler or an
interpreter. Install the matching package first when you want to run the
examples:

```text
nw install nasm
nw install python
nw install BookLang
```

After installation the books are available here:

```text
/home/BookLang/README.md          this file
/home/BookLang/nasm.md            NASM syntax and guide
/home/BookLang/python.md          Python syntax and guide
/home/BookLang/examples/hello.asm ELF64 example
/home/BookLang/examples/hello.py  a small Python demo
```

Read a book with `cat` or open it in the editor:

```text
cat /home/BookLang/nasm.md
edit /home/BookLang/python.md
```

## Suggested path

1. Read `nasm.md` if you want to understand registers, memory, the stack and
   system calls. Start with the flat-binary example in `/home/nasm/hello.asm`,
   then assemble the ELF64 example and link it with NwOS's built-in `link`
   command.
2. Read `python.md` if you want to write scripts without managing registers.
   It lists the supported language subset and the features NwOS deliberately
   leaves out.
3. Copy an example into your home directory, change it, and run it. Files in
   `/home/BookLang/` belong to the package and may be replaced when the
   package is reinstalled.

## Where the tools live

After `nw install nasm` and `nw install python`:

```text
/bin/nasm                          assembler
/bin/python                        Python 3 subset runtime
/home/nasm/hello.asm               boot-sector example
/home/nasm/hello64.asm             ELF64 example
/home/python/hello.py              Python example
```

Both tools are ordinary static ELF64 programs. NwOS runs them through its
generic native loader and Linux-compatible syscall layer; neither tool is
linked into the kernel. NASM output can be linked inside NwOS: `link hello.o
-o hello.nwo` (NWO64 image) or `link hello.o -o hello.elf` (ELF64 executable).
