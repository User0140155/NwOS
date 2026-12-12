# Python on NwOS

NwOS ships a Python 3 runtime as an ordinary installable local package. It is
a static, Linux-compatible ELF64 program that NwOS runs through its generic
native loader; no Python code is linked into the kernel. The runtime supports
both scripts and an interactive REPL:

```text
user@nwos~$ nw install python
Installing /bin/python...
Installing /home/python/PYTHON-LICENSE...
Installing /home/python/hello.py...
...
Installed python 3.12.0 (6 files)

user@nwos~$ python /home/python/hello.py
Hello from Python on NwOS!
Python is running natively without ELF

user@nwos~$ python
NwOS Python 3.12 subset (type exit() to leave)
>>> 1 + 2
3
>>> exit()
user@nwos~$
```

Scripts can also be launched directly (`hello.py`) or through `run`:

```text
nw run python          # run the installed runtime
python3 /home/python/demo.py
run /home/python/demo.py
python args.py one two # sys.argv is ['args.py', 'one', 'two']
```

## Layout

```text
ports/python/
├── build.sh              builds and installs the static runtime payload
├── python.port.md        this document
├── cpython/              unmodified CPython 3.16.0a2 reference source
└── nwos/
    ├── README.md         integration contract and limits
    ├── main.c            CLI entry, script dispatch and REPL
    ├── shim.c            Linux syscall/libc shim for the NwOS loader
    ├── nwos_python.h     port configuration
    └── runtime/
        ├── python_internal.h  shared types, limits and prototypes
        ├── python_parse.c     tokenizer, parser, AST, arena allocator
        ├── python_runtime.c   values, scopes, frames, errors, script entry
        ├── python_eval.c      expression/statement evaluation and operators
        ├── python_builtins.c  builtins plus math/random/time/sys/os modules
        └── python_methods.c   string/list/dict/file methods and open()
```

`build.sh` compiles those sources into `ports/python/build/python`, copies the
result to `local/python/python`, strips it and refreshes
`local/python/PYTHON-LICENSE`. The installable payload is `local/python/`:

```ini
NAME=python
VERSION=3.12.0
DESCRIPTION=Python 3 subset runtime (static ELF64) with example programs
COMMAND=python
EXEC=/bin/python
FILES=python:/bin/python,PYTHON-LICENSE:/home/python/PYTHON-LICENSE,hello.py:/home/python/hello.py,...
```

`tools/gen_packages.py` embeds the payload into the kernel image as data and
`nw install python` writes the files to `/bin/python` and `/home/python/`.
The kernel itself contains only the generic shell wrapper
(`sys/kernel/shell/python_command.c`), the native ELF loader and the syscall
layer.

## Design decision: compact native subset, not a full CPython port

NwOS now has a generic static-ELF64 loader and a Linux-compatible syscall
layer, so the runtime can run as a real user-space program. It is still not
the upstream CPython build: CPython expects threads, dynamic linking, a large
libc and a POSIX process model. Instead:

- the upstream CPython tree is vendored unchanged as the language reference;
- the runtime implements a practical Python 3 subset on top of the NwOS shim;
- the split parser/evaluator/builtins layout keeps it maintainable and leaves
  room for a fuller CPython port later.

This keeps `.py` files first-class: they can be installed, edited in the file
manager, and executed from the shell or GUI terminal.

## Supported language

- literals: integers, floats, strings (single/double quoted with escapes),
  `True`, `False`, `None`, lists, dicts
- variables and multiple/tuple assignment (`a, b = 1, 2`)
- arithmetic `+ - * / // % **`, comparisons, `and`/`or`/`not`,
  `in`/`not in`, `is`/`is not`
- conditional expressions (`x if cond else y`)
- `if` / `elif` / `else`, `while`, `for ... in`, `break`, `continue`, `pass`
- loop unpacking (`for i, value in enumerate(items)`)
- functions with positional arguments, `return`, recursion, `global`
- `import` and `from ... import` for the built-in modules
- string indexing and slicing, including negative steps
- list and dict mutation and the usual methods
- file `open()` with `read`, `readline`, `write`, `writelines`, `close`
- `input()` for interactive programs

### Builtins

`print`, `input`, `len`, `range`, `int`, `float`, `str`, `bool`, `abs`,
`min`, `max`, `sum`, `list`, `dict`, `tuple`, `sorted`, `reversed`,
`enumerate`, `zip`, `type`, `isinstance`, `round`, `repr`, `ord`, `chr`,
`open`, `exit`, `quit`, `hex`, `oct`, `bin`, `all`, `any`, `map`, `filter`,
`id`, `hash`, `sleep`, `getattr`, `hasattr`, `setattr`.

### Modules

- `math`: constants and the common numeric functions (`sqrt`, `floor`,
  `ceil`, trigonometry, `pow`, `log`, …)
- `random`: `seed`, `random`, `randint`, `choice`, `shuffle`
- `time`: clock helpers and `sleep`
- `sys`: `version`, `argv`, `platform`, `exit`
- `os`: directory listing, path helpers and a few filesystem calls

## Deliberately unsupported

The subset is documented rather than silently failing. The following are not
implemented yet:

- `class` / inheritance and exceptions (`try` / `except` / `raise`)
- comprehensions (`[x for x in ...]`) and generator expressions
- `with`, `lambda`, decorators, keyword/default/variadic arguments
- f-strings (use `"{}".format(...)` or `%` formatting)
- slices in assignment targets
- multiple modules per file (`from foo import bar` only resolves built-ins)
- threads, subprocesses and sockets

Scripts that need these should be simplified to the supported subset. Errors
are reported with a line number and a Python-style `NameError`,
`TypeError`, `IndexError`, `ValueError`, `FileNotFoundError`,
`MemoryError` or `SyntaxError` message.

## Resource limits

| Item | Limit |
| --- | --- |
| Interpreter arena | 8 MiB (512 KiB fallback) |
| Source / file buffer | 256 KiB |
| Line length | 2048 bytes |
| Function arguments | 32 |
| Call depth | 64 |
| Loop iterations per run | 20,000,000 |

When the arena is exhausted the interpreter reports `MemoryError` instead of
corrupting the filesystem or hanging.

## Building

From the repository root:

```bash
MUSL_GCC=/path/to/musl-gcc ./ports/python/build.sh
python3 tools/gen_packages.py
make -j"$(nproc)"
make iso
```

`build.sh` never modifies `cpython/`. It compiles the runtime with musl-gcc
into a static, non-PIE ELF64 program, copies it to `local/python/python`,
strips it and refreshes the license copy. Re-run `tools/gen_packages.py` so
the new payload is embedded in the kernel image, then rebuild the ISO.

## Testing

`local/python/selftest.py` exercises numbers, strings, lists, dicts,
slicing, functions, recursion, imports, file I/O and builtins. After
`nw install python`:

```text
python /home/python/selftest.py
```

The expected final line is `== self-test complete ==`. For headless testing,
build with serial mirroring enabled and capture COM1:

```bash
make clean
make SERIAL_DEBUG=1 -j"$(nproc)"
make SERIAL_DEBUG=1 iso
qemu-system-x86_64 -cdrom NwOS.iso -display none -serial file:serial.log ...
```

Serial output is disabled in normal release builds (`SERIAL_DEBUG=0`), so a
missing COM1 port cannot stall real hardware.

## License

The NwOS runtime sources are part of NwOS and use the project's GPL-2.0-only
license. The vendored `cpython/` tree keeps its own license in
`cpython/LICENSE`; it is not compiled and is included only as a reference.
The installable payload carries a copy at `/home/python/PYTHON-LICENSE`.
