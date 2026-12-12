# NwOS

<img width="638" height="479" alt="nwfetch" src="https://github.com/user-attachments/assets/febfe88c-9a03-4a39-b7d3-1f21a3ac1d9c" />

x64 operating system written in C and NASM from scratch

## ⚠️ Official Developer Account Update

I lost access to my previous GitHub account due to 2FA recovery issues.

This is my new official account. I am the original developer of **NwOS** and **NwC**. My username has changed slightly, but the projects are still mine.

All future updates and development will continue here.

Thank you for your understanding and support!

**New official profile:** https://github.com/User0140155

**Old profile (if you need archives of <v1.4.6):** https://github.com/User014015/

## Contributing

You are welcome to:
- Fork NwOS.
- Modify its kernel and drivers.
- Create your own operating system based on NwOS.
- Distribute modified versions.
- Develop independent components.

Please preserve all applicable copyright
and license notices.

Modified NwOS source files must comply
with the original project's license.

Read 'CONTRIBUTING.md' for more information.

## License

NwOS is licensed under the GNU General Public License
v2.0 only (GPL-2.0-only).

Copyright (C) 2026 User0140155.

See [LICENSE](LICENSE) for the full license text.

## Tiktok page
(Russian account)

https://www.tiktok.com/@csplayer421

## Compiler

to compile File you need:

learn NwC (tutorial file: NWCTutorial)

## Games
- 1.Guess Number
- 2.Word Game
- 3.Rock Paper Scissors
- 4.Coin Flip
- 5.Dice
- 6.Higher / Lower
- 7.Math Quiz
- 8.Hangman
- 9.Tic Tac Toe

## Language
The installer offers English, Russian and Ukrainian (keys `1`, `2`, `3`).
The selection is stored in `/sys/sys.conf` as `lang=en|ru|uk` and applies to
the shell, help, settings, boot messages and GUI dialogs. Cyrillic text is
rendered by the built-in framebuffer font; command names and typed fields stay
in ASCII.

## Python

A Python 3 subset runs directly on NwOS. Install the examples and start the
interpreter from the shell:

```bash
nw install python
python /home/python/hello.py
python /home/python/selftest.py
python                      # interactive REPL, exit() to leave
```

`.py` files can also be started by path (`/home/python/demo.py`) or with
`run`. The runtime supports the usual control flow, functions, strings,
lists, dicts, slicing, file I/O, `input()` and the `math`, `random`, `time`,
`sys` and `os` modules. It is a kernel-native subset rather than a userspace
CPython build; the upstream CPython tree is kept as a reference under
`ports/python/cpython/`. See [ports/python/python.port.md](ports/python/python.port.md)
for the full feature list and limits.

The `NwDoom`, `rotcube`, `snake` and `tictactoe` demos are also installable
local packages:

```bash
nw install NwDoom
nw run NwDoom
```

## NASM, linking and BookLang

NASM 3.02 is available as an installable package. Object files produced with
`nasm -f elf64` can be linked inside NwOS with `link`; no host linker is
needed:

```bash
nw install nasm
nw install BookLang
cd /home/nasm
nasm -f elf64 hello64.asm -o hello64.o
link hello64.o -o hello64.nwo        # compact NWO64 image
link hello64.o -o hello64.elf        # normal ELF64 executable
run hello64.elf
```

`link` also accepts several objects and resolves global symbols between them.
The `BookLang` package copies a getting-started guide, full NASM and Python
syntax references and example programs to `/home/BookLang/`:

```bash
cat /home/BookLang/nasm.md
cat /home/BookLang/python.md
```

## Editor and hex editor

`edit <file>` opens the full-screen editor. It uses a dynamically allocated
buffer, supports files up to 4 MiB and up to 1,000,000 lines, and keeps
Home/End, Page Up/Page Down, Delete and horizontal scrolling for long lines.
`Ctrl+S` saves, `Ctrl+X` exits and `F5` builds `.nw` sources.

`hexview <file>` shows a hex and ASCII dump. `hexedit <file>` edits the first
4096 bytes as hex or ASCII: `Tab` switches modes, `Ctrl+S` saves and `Esc`
exits. Larger files are opened read-only so saving cannot truncate them. The
shell input line itself supports Left/Right, Home/End, Delete and history
recall while editing a command.

## Build and run

For real hardware check 'REALPC_READ.txt'

For qemu:

download iso from releases,
or use this:
```bash
git clone https://github.com/User0140155/NwOS/
bash disk
bash build.sh
bash run.sh
```

Then run:
```bash
qemu-system-x86_64 \
    -boot d \
    -cdrom NwOS.iso
    -m 128M \
    -nic user,model=e1000 \  # or model=rtl8139
    -drive file=disk.img,format=raw,if=ide,index=0 \
    -display sdl,grab-mod=rctrl
```

(Before this, make sure that you has a virtual img/vdi disk)

```bash
qemu-img create -f raw disk.img 50M
```

## Compilers to build

clang, nasm, ld, linux (for .sh), nwc (optional)

## Run

Run,

type command help for help

## Security notice

NwOS is a **hobby operating system**. It is **not designed for production use**.

Network stack:
- No firewall
- No rate limiting
- No IPv6
- Basic IPv4 only (ARP, ICMP, UDP, DNS)
- `ping` works for ICMP echo (in QEMU user networking, external hosts may be unreachable; use `ping 10.0.2.2` / `ping 10.0.2.3` to test)

**Do not expose NwOS to untrusted networks.** Use only in QEMU or isolated lab environments.

## Screenshots

Check:
```bash
screenshots/(any version)/
```

## NwC

Nwc - its a compiler that works in NwOS

![NwC Logo](docs/nwc-logo.svg)
