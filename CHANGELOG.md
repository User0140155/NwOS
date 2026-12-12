# Changelog

## Unreleased — Python, native programs and local packages

### Native ELF64 programs and NASM
- Added a generic static-ELF64 loader to the kernel: programs are mapped at
  their requested virtual addresses, run in user mode and call the kernel
  through a Linux-compatible syscall layer with `argv` support.
- Added `local/nasm/` as an installable package: NASM 3.02 is shipped as a
  static ELF64 payload at `/bin/nasm`, with its BSD-2-Clause license and
  example `.asm` files.
- Added `ports/nasm/build.sh` for a reproducible static musl build and
  ignored vendored NASM build outputs in `.gitignore`.
- Fixed NASM assembly failures:
  - `getrlimit`/`prlimit64` now fill `struct rlimit` instead of returning
    success with uninitialised data (this made NASM report
    `expression too long`).
  - `brk` is monotonic so it cannot move the break back into live `mmap`
    allocations and corrupt the heap.
  - Native programs inherit the shell's current directory instead of the
    directory of their executable, so relative paths work after `cd`.
  - Added `writev` so programs that write output through `stdio` work.
- Verified `nasm -v`, `nasm -f bin hello.asm -o hello.bin` (valid 512-byte
  boot sector) and `nasm -f elf64 hello64.asm -o hello64.o` in QEMU.

### Native object linker
- `link` now accepts NASM ELF64 relocatable objects (`.o`) in addition to
  `.set`/`.nw` inputs and produces either a NWO64 image or a normal ELF64
  executable:
  - `link start.o msg.o -o hello.nwo`
  - `link start.o msg.o -o hello.elf`
- Implemented a minimal in-kernel ELF64 linker that merges sections into
  executable, read-only, data and BSS regions and applies
  `R_X86_64_64`, `PC32`, `PLT32`, `32`, `32S` and `PC64` relocations.
- NWO output records the absolute relocations that the NWO64 loader rebases;
  ELF output is fully linked and loaded at `0x401000` by the generic ELF
  loader. Object files and the linked image are allocated from the physical
  memory manager instead of fixed kernel buffers.

### Python runtime
- Added an installable Python 3 subset runtime, shipped as a static
  Linux-compatible ELF64 payload at `/bin/python` instead of being linked
  into the kernel. NwOS runs it through its generic native loader.
- Supports `python`, `python3`, `run file.py`, `python file.py`,
  `python -c "..."`, `python --version`, an interactive REPL and `argv`
  forwarding (`sys.argv`).
- Supports variables, arithmetic, comparisons, `and`/`or`/`not`,
  `in`/`is`, conditional expressions, `if`/`while`/`for`, functions and
  recursion, strings, lists, dicts, slicing (including negative steps), tuple
  assignment and loop unpacking, file I/O, `input()` and built-in modules
  `math`, `random`, `time`, `sys` and `os`.
- Added a documented unsupported set (classes, exceptions, comprehensions,
  `with`, `lambda`, keyword/default arguments, f-strings) with Python-style
  error messages and line numbers.
- Added `local/python/` with `hello.py`, `demo.py`, `args.py` and
  `selftest.py`; `nw install python` copies them to `/home/python/`.
- Added `ports/python/` with the vendored CPython reference tree, integration
  notes, a port header and a build helper.

### Shell and editor
- The shell and the GUI terminal now support cursor editing while typing:
  Left/Right, Home/End, Delete, Backspace at the cursor, Tab as four spaces,
  and inserting in the middle of the line. Up/Down recall history at the end
  of the line.
- Shell input repaints only the prompt and the wrapped rows that changed
  instead of clearing and redrawing the whole screen on every key.
- Rewrote the full-screen `edit` editor around a flat, pmm-backed text buffer
  and a line-start offset table. It now opens files up to 4 MiB and supports
  up to 1,000,000 lines, with dynamic load/save and incremental line-offset
  updates while typing.
- The editor gained Home/End, Page Up/Page Down, Delete, horizontal scrolling
  for long lines and eight-digit line numbers. `Ctrl+S` saves, `Ctrl+X` exits
  and `F5` still builds `.nw` sources.
- Added `hexedit <file>`: a full-screen hex and ASCII editor with arrow,
  Page Up/Page Down, Home/End and Backspace navigation, `Tab` to switch
  between hex and ASCII entry, `Ctrl+S` to save and `Esc` to exit with a save
  prompt. The editable window is limited to 4096 bytes, matching `hexview`;
  larger files are opened read-only so a save cannot truncate them.
- `hexview` now reads files in chunks, shows eight-digit offsets, prints an
  ASCII column, reports the real file size and truncates long dumps at 4096
  bytes instead of silently stopping.

### Local packages
- Extended `local/` packages with artifact payloads:
  `FILES=source:absolute_destination`. The generator embeds the files and
  `nw install` writes them directly, creating parent directories.
- Converted `NwDoom`, `rotcube`, `snake` and `tictactoe` into installable
  artifact packages, alongside the existing NwC source packages.
- Added `local/BookLang/`, a documentation-only package with a getting-started
  guide plus full NASM and Python syntax references. Install it with
  `nw install BookLang`; the books are copied to `/home/BookLang/`.
- `nw remove` now deletes every tracked package file, not only
  `/home/pkg/<name>.nwo`.

### Fixes
- `continue` and `break` now propagate correctly out of loop bodies.
- Negative-step slices (`items[::-1]`) use Python's default start/stop.
- `and`/`or` return their operands instead of coercing to booleans.
- `float()` and `int()` reject trailing garbage and accept surrounding
  whitespace consistently.
- `hex()` uses lowercase digits and `0x` prefixes like Python.

## 2.0.0 (2026-11-29)

The big 2.0 release. The full original GUI is restored and extended — nothing
was cut from the old file manager, editor, calculator, settings or monitor.

### GUI — NwGUI 2
- Rebranded desktop as **NwGUI 2**, OS version `2.0.0`.
- Restored all six original windows (terminal, file manager, editor,
  calculator, settings, monitor) with working close buttons and mouse input.
- GUI terminal now dispatches through the ordinary console command table, so
  every console command works inside the GUI terminal.

### New shell commands
- `photo [-watch] "path/image.png|jpg"` — full-screen image viewer. Watch mode
  auto-refreshes every 2 seconds with `R` to force reload and `ESC` to close.
  Bare and relative names resolve from the current directory, then `/sys/` and
  `/sys/images/`.
- `rename <old> <new>` — rename files and directories.
- `search <part-of-name>` — scan every accessible NwOS drive for matches.
- `get -html "http://site"` — minimal plain-HTTP/1.0 page fetch. HTTPS and a
  full browser are postponed.

### Images
- Fixed JPEG decoding: MSB-first entropy bits, JPEG-specific Huffman decoding,
  canonical code tables with 16-bit lengths, and symbol-values parsing in DHT.
- Fixed PNG decoding of larger images with aspect-preserving scale-out.
- Raised `VM_IMAGE_FILE_MAX` to 512 KB; images up to 640x480 are supported.

### NwC 3D, textures and games
- New builtins: `nw::draw!LINE`, `nw::tri`, `nw::cube3d`, `nw::pyramid3d`,
  `nw::line3d`, `nw::sin`, `nw::cos`, and `nw::flush()`.
- New texture builtins: `nw::texload(path, slot)`, `nw::texrect(slot,x,y,w,h)`,
  `nw::texcol(slot,u,x,y,h,shade)` and
  `nw::texcolw(slot,u,x,y,w,h,shade)`. Pictures are resampled to 64x64 with
  integer shading; `nw::sin`/`nw::cos` return the value multiplied by 256.
- Added demos: `NwDev/rotcube.nw` (rotating 3D), `NwDev/snake.nw`,
  `NwDev/tictactoe.nw`, and the modular `NwDoom/` first-person demo. `NwDoom`
  replaces the old yellow `raycast` with textured wall slices, chasing monsters,
  a double-barrel shotgun with recoil/muzzle flash, a depth buffer and a HUD.
  Floor, grass and wall textures are replaceable files in `NwDoom/textures/`.
- Fixed `global` resolution so variables declared in `main()` are shared by
  functions in multi-file linked programs.
- Fixed the `pass` keyword conflict in `gui.nw` (renamed the local to `pss`).

### Stability and network
- Depth-aware NWO graphics teardown prevents hangs when a program is launched
  from the GUI terminal or exited with `ESC`.
- Keyboard reads are interruptible; Ctrl+C and `ESC` stop games instead of
  blocking the whole OS. Snake and tic-tac-toe use timed polls.
- Fixed TCP state, checksum pseudo-header byte order and ACK field; `get -html`
  works against local servers and `http://example.com`.

### Memory
- `PMM_PHYS_LIMIT` is now 512 GB (`0x8000000000`, 512 GiB), with a 4 TiB
  bootstrap identity map. The QEMU test configuration still uses 192 MB of RAM.

### Languages
- The installer now asks for a language first: `1 English`, `2 Русский`,
  `3 Українська` (Enter confirms, Esc cancels). The choice is saved as
  `lang=en|ru|uk` in `/sys/sys.conf` and persists after reboot. Existing
  installations keep their current language; `lang_def` is still accepted as
  a fallback.
- Localized installer, settings, help, boot messages and GUI dialogs; brand
  names, paths, command tokens, hostnames and typed confirmation words stay
  untranslated. Typed fields remain ASCII-only.
- The framebuffer terminal, GUI terminal and boot screen render Cyrillic via a
  built-in 8x8 font with UTF-8 decoding.

### Assets
- More static files live under `sys/rootfs/` instead of being embedded in RAM.
- Added `sys/rootfs/sys/disk_icon.jpg`, the NwDoom textures in
  `sys/rootfs/sys/doom/`, and the `.nwo` demos under `sys/rootfs/bin/`.

## 1.5.3
Previous release.
