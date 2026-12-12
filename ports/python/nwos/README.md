# NwOS Python integration

This directory contains the NwOS-specific sources for the Python port. The
runtime is compiled into a static, Linux-compatible ELF64 program and shipped
through the local package repository as `/bin/python`; it is **not** linked
into the kernel. The kernel only provides the generic native ELF loader, the
syscall layer and the `python`/`run` shell wrappers.

## Layout

| Path | Purpose |
| --- | --- |
| `main.c` | CLI entry point: REPL, `python file.py [args]`, `python -c "code"` |
| `shim.c` | Host shim implementing the kernel-facing API with Linux syscalls |
| `nwos_internal.h` | Types and helpers shared with the runtime |
| `nwos_python.h` | Port configuration and documented contract |
| `runtime/` | Parser, evaluator, values, builtins and methods |

`build.sh` compiles `main.c`, `shim.c` and every file in `runtime/` with
musl-gcc into `ports/python/build/python`, then installs it as
`local/python/python`.

## Runtime contract

`runtime/python_internal.h` exposes:

| Function | Purpose |
| --- | --- |
| `py_run_source(source, len, filename, argc, argv)` | Parse and execute a whole script. |
| `py_execute_repl_line(source, len)` | Execute one interactive line. |
| `py_import_module(name, out)` | Resolve built-in modules such as `math`. |

`main.c` implements `python`, `python file.py [args]`, `python -c "..."` and
the interactive REPL. `sys.argv` receives the forwarded arguments.

## Host services

The shim maps the runtime's needs onto the Linux-compatible syscall layer
provided by the NwOS native loader:

- terminal output through `write`
- keyboard input through `read`
- files through `open` / `read` / `write` / `close`
- memory through `mmap` and `brk`
- time through `clock_gettime` / `nanosleep`
- randomness through `getrandom`

Because the runtime is an ordinary ELF64 program, it can be rebuilt and
reinstalled without touching the kernel; only `tools/gen_packages.py` and a
kernel rebuild are needed to embed the new payload in the ISO.

## Resource limits

| Limit | Default |
| --- | --- |
| Interpreter arena | 8 MiB (512 KiB fallback) |
| Source buffer | 1 MiB (`main.c`), 256 KiB for included files |
| Script line length | 2048 bytes |
| Function arguments | 32 |
| Function parameters | 16 |
| Call depth | 64 |
| Loop iterations per run | 20,000,000 |
| File buffer | 256 KiB |

See `runtime/python_internal.h` for the authoritative constants.

## Adding a builtin or module

1. Declare the node/value helpers in `runtime/python_internal.h` if new AST
   nodes or value types are required.
2. Implement the operation in `runtime/python_builtins.c` (builtins and
   modules), `runtime/python_methods.c` (string/list/dict/file methods) or
   `runtime/python_eval.c` (operators and statements).
3. Register the name in the relevant table and add a case to the dispatcher.
4. Add a line to `local/python/selftest.py` so the QEMU test covers the new
   behaviour.

## Upstream source

`../cpython/` is an unmodified reference checkout of CPython 3.16.0a2. Its
license is in `../cpython/LICENSE`. No files in that tree are compiled into
NwOS; it is vendored so the subset can be compared against the real grammar
and semantics.
