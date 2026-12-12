# nw Package manager
NwOS ships a local package manager. It installs programs and data that are
embedded in the running NwOS image, so packages work without a network.

NwOS folder with installed programs is: `home/pkg/`

Package sources live in `local/` (in the OS source tree).

## Commands

```bash
nw list              - list packages in the local repository
nw install <pkg>     - install a package
nw update            - reinstall every installed package
nw remove  <pkg>     - remove an installed package
nw run <pkg>         - run an installed package
nw --help            - show package manager help
```

Aliases kept for the original syntax: `nw -S <pkg>`, `nw -R <pkg>`,
and `nw -lc`.

## Local repository

Package sources live in `local/`. Every package is either:

- a flat `local/<name>.nw` file, or
- a directory `local/<name>/` with a `package.conf` and its payload.

`tools/gen_packages.py` scans `local/` during the build and embeds the
repository into the kernel as `sys/kernel/packages_data.h`.

### Source packages (compiled on install)

A source package contains NwC code. `nw install` compiles it inside the
kernel and writes `/home/pkg/<name>.nwo`.

Example `local/hello/package.conf`:

```ini
NAME=hello
VERSION=1.0
DESCRIPTION=Test package installed from local repo
COMMAND=hello
SOURCE=main.nw
```

If `package.conf` is omitted, the directory name becomes the package name
and `main.nw`/`<name>.nw` is used as the source. NwC sources are limited to
16 KiB.

### Artifact packages (files copied on install)

A package can also ship prebuilt `.nwo` programs and data files. List them
with `FILES` as comma-separated `source:absolute_destination` pairs:

```ini
NAME=python
VERSION=3.12.0
DESCRIPTION=Python 3 runtime with example programs
COMMAND=python
EXEC=/bin/python
FILES=python:/bin/python,hello.py:/home/python/hello.py,selftest.py:/home/python/selftest.py
```

This is how the game demos, NASM and the Python runtime are distributed:

| Package | What it installs |
| --- | --- |
| `NwDoom` | `/home/pkg/NwDoom.nwo` plus texture PNGs under `/sys/doom/` |
| `rotcube` | `/home/pkg/rotcube.nwo` |
| `snake` | `/home/pkg/snake.nwo` |
| `tictactoe` | `/home/pkg/tictactoe.nwo` |
| `nasm` | `/bin/nasm` (static ELF64), license and example `.asm` files |
| `python` | `/bin/python` (static ELF64) plus `/home/python/*.py` examples and the self-test |
| `BookLang` | `/home/BookLang/README.md`, `nasm.md`, `python.md` and two example programs |

Destinations are absolute; missing parent directories are created during
install. A package may mix `SOURCE` and `FILES`, but most packages use one
or the other.

Artifact packages that install a native executable set `EXEC` to its absolute
path:

```ini
NAME=nasm
VERSION=3.02
COMMAND=nasm
EXEC=/bin/nasm
FILES=nasm:/bin/nasm,LICENSE:/home/pkg/nasm.LICENSE
```

`EXEC` makes `nw run <pkg>` and the package `COMMAND` invoke that file with
the remaining shell arguments. Native payloads are static, Linux-compatible
ELF64 binaries; NwOS runs them through its generic ELF64 loader, so no NASM or
Python code is linked into the kernel.

## Installed packages

`nw install <pkg>` writes every payload file. Source packages are compiled to
`/home/pkg/<pkg>.nwo`; artifact packages copy their `.nwo` and data files to
the destinations declared in `package.conf`.

After installation:

- `nw run <pkg>` runs the package's `.nwo` or the native executable named by
  `EXEC` (for artifact packages the first `.nwo` listed in `FILES` is used when
  no `EXEC` is set);
- the package's `COMMAND` also works as a short shell command (for example
  `python`), provided the package installed an executable;
- `nw update` reinstalls all installed packages from the repository embedded
  in the currently booted image;
- `nw remove <pkg>` deletes the installed `.nwo` and every file tracked by
  the package.

## Package payload limits

- NwC source: 16 KiB per package.
- Individual embedded file: 2 MiB.
- Package name: letters, digits, `_` and `-` only.
- `FILES` destinations must be absolute paths.

## Adding a package

1. Create `local/<name>/`.
2. Add `package.conf` with at least `NAME`, `VERSION` and either `SOURCE` or
   `FILES`.
3. Put the source or payload files next to it.
4. Rebuild (`make` or `./ports/python/build.sh runtime` for Python work) so
   `packages_data.h` is regenerated.
5. Test with `nw list`, `nw install <name>` and `nw run <name>`.
