# NASM on NwOS

NASM (the Netwide Assembler) turns assembly source into machine code. The
NwOS package installs version 3.02 at `/bin/nasm` together with a BSD-2-Clause
license and two small examples under `/home/nasm/`.

```text
nw install nasm
nasm -v
```

NASM is a normal static ELF64 program. It is not linked into the kernel; NwOS
starts it through the generic native loader and the Linux-compatible syscall
layer. Relative paths resolve against the shell's current directory.

## Command line

```text
nasm -f bin   hello.asm  -o hello.bin     flat binary (boot sectors)
nasm -f elf64 hello64.asm -o hello64.o    relocatable 64-bit object
nasm -v                                   version
nasm -h                                   help
```

Useful options:

```text
-f <format>     output format: bin, elf64, elf32, ...
-o <file>       output file name
-l <file>       write a listing with addresses and bytes
-Dname=value    define a preprocessor symbol
-I<dir>         add an include directory
-w+error        promote a warning to an error
```

`-f bin` writes exactly the bytes described by the source. `-f elf64` writes a
relocatable object (`ET_REL`) with sections and a symbol table. NwOS can link
one or more of these objects with its built-in `link` command; it does not
need a development machine. See [Linking objects](#linking-objects) below.

## Source layout

NASM source is line oriented. A line may contain a label, an instruction or a
directive, and a comment that starts with `;`.

```nasm
; comment
section .text
global _start

_start:
    mov eax, 60        ; syscall number for exit
    xor edi, edi       ; status 0
    syscall
```

Case does not matter for instructions and registers. Labels are case
sensitive. A label may be followed by a colon; local labels begin with a dot
and belong to the previous non-local label.

```nasm
print_loop:
.loop:
    dec ecx
    jnz .loop          ; resolves relative to print_loop
```

## Bits, origin and sections

```nasm
bits 16                ; 16-bit code (real mode / boot sector)
bits 32                ; 32-bit code
bits 64                ; 64-bit code (long mode)

org 0x7C00             ; address assumed for labels in a flat binary
```

Common sections:

```nasm
section .text          ; executable code
section .data          ; initialised read/write data
section .rodata        ; read-only data used by the linker
section .bss           ; zero-initialised data, no bytes in the file
section .stack         ; example stack area used by some kernels
```

In a flat binary the section names are only markers; `-f bin` concatenates
the emitted bytes in source order. In an ELF object the names give the linker
permissions and grouping.

## Directives

```nasm
db 0x55, 0xAA          ; bytes
dw 0x1234              ; 16-bit words
dd 0xDEADBEEF          ; 32-bit double words
dq 0x0123456789ABCDEF  ; 64-bit quad words
resb 16                ; reserve 16 uninitialised bytes
resw 8                 ; reserve 8 words
resd 4                 ; reserve 4 double words
resq 2                 ; reserve 2 quad words

message: db "Hello", 10, 0
length:  equ $ - message   ; current address minus label address
buffer:  times 64 db 0     ; repeat a directive
         align 16          ; pad to a 16-byte boundary
         alignb 8          ; align inside .bss
```

`$` is the current address and `$$` is the address of the start of the current
section. `$-$$` therefore means "bytes emitted so far in this section".

Strings are byte sequences, not a separate type. You choose the terminator:

```nasm
name:  db "NwOS", 0    ; C-style NUL terminator
line:  db "Hi", 10     ; newline
```

## Registers (64-bit)

| 64-bit | 32-bit | 16-bit | 8-bit | Typical use |
| --- | --- | --- | --- | --- |
| rax | eax | ax | al/ah | return value, syscall number |
| rbx | ebx | bx | bl/bh | callee-saved general register |
| rcx | ecx | cx | cl/ch | counter, fourth argument |
| rdx | edx | dx | dl/dh | second argument |
| rsi | esi | si | sil | source pointer, second syscall argument |
| rdi | edi | di | dil | destination pointer, first argument |
| rbp | ebp | bp | bpl | frame pointer (callee-saved) |
| rsp | esp | sp | spl | stack pointer |
| r8-r15 | r8d-r15d | r8w-r15w | r8b-r15b | extra registers and arguments |

Writing a 32-bit register clears the upper 32 bits of the 64-bit register.
Moving to a 16-bit or 8-bit register leaves the other bits unchanged.

## Instructions you will use first

```nasm
mov  rax, 1            ; copy an immediate or register
mov  rbx, rax
lea  rsi, [rel msg]    ; load an address (no memory access)
xchg rax, rbx          ; swap

add  rax, 10
sub  rax, 1
inc  rax
dec  rax
neg  rax
imul rax, rbx          ; signed multiply
idiv rbx               ; signed divide rdx:rax by rbx

and  rax, 0xFF
or   rax, 0x80
xor  rax, rax          ; fast way to zero a register
not  rax
shl  rax, 1            ; shift left
shr  rax, 1            ; logical shift right
sar  rax, 1            ; arithmetic shift right

cmp  rax, rbx          ; subtract for flags only
test rax, rax          ; AND for flags only
jmp  label
je   label             ; equal / zero
jne  label             ; not equal / not zero
jl   label             ; signed less
jle  label             ; signed less or equal
jg   label             ; signed greater
jge  label             ; signed greater or equal
jb   label             ; unsigned below
jbe  label             ; unsigned below or equal
ja   label             ; unsigned above
jae  label             ; unsigned above or equal

call function
ret
push rax
pop  rbx
syscall
```

Conditional suffixes follow `cmp`/`test`: `e` (equal), `ne`, `l`, `le`, `g`,
`ge`, `b`, `be`, `a`, `ae`, `z`, `nz`, `s`, `ns`, `o`, `no`.

## Addressing modes

```nasm
mov rax, [rbx]             ; value at address in rbx
mov rax, [rbx + 8]         ; base + displacement
mov rax, [rbx + rcx]       ; base + index
mov rax, [rbx + rcx*8]     ; base + scaled index
mov rax, [rbx + rcx*8 + 16]
mov rax, [rel message]     ; RIP-relative (64-bit, recommended)
```

In 64-bit mode use `default rel` at the top of the file and write
`[rel label]` for data in the same image. Absolute 32-bit addresses are only
safe when the linker places the image below 4 GiB.

## Data representation

x86-64 is little endian. A 32-bit value stored at an address has its least
significant byte first.

```nasm
value: dd 0x11223344
; memory: 44 33 22 11
```

Use the correct width with memory operands:

```nasm
mov byte  [buffer], 'A'    ; one byte
mov word  [buffer], 0x1234 ; two bytes
mov dword [buffer], 1      ; four bytes
mov qword [buffer], 1      ; eight bytes
```

Without a size keyword NASM infers the width from the register, for example
`mov [buffer], al` is a byte store and `mov [buffer], rax` is a qword store.

## Stack

The stack grows down. `push` subtracts 8 from `rsp` and stores a qword;
`pop` loads a qword and adds 8. Keep `rsp` 16-byte aligned before calling
code that expects the System V ABI.

```nasm
push rbp
mov  rbp, rsp
sub  rsp, 32           ; local space
; ... use [rbp - 8], [rbp - 16], ...
mov  rsp, rbp
pop  rbp
ret
```

## A boot sector

A 512-byte boot sector is loaded by the firmware at `0x7C00` in 16-bit real
mode. It must end with the signature `0xAA55` in the last two bytes.

```nasm
bits 16
org 0x7C00

start:
    mov ax, 0x1234
    jmp $              ; halt here forever

times 510 - ($ - $$) db 0
dw 0xAA55
```

Assemble and inspect it:

```text
cd /home/nasm
nasm -f bin hello.asm -o hello.bin
hexview hello.bin
```

A valid file is exactly 512 bytes and the last two bytes are `55 AA`.
`times 510 - ($ - $$) db 0` pads everything between the code and the
signature.

## A 64-bit ELF object

The Linux-compatible NwOS syscall layer follows the usual x86-64 Linux calling
convention:

| Register | Syscall meaning |
| --- | --- |
| rax | syscall number |
| rdi | first argument |
| rsi | second argument |
| rdx | third argument |
| r10 | fourth argument |
| r8 | fifth argument |
| r9 | sixth argument |

Common numbers: `1` = write, `60` = exit. The `write` syscall takes a file
descriptor, a buffer pointer and a length.

```nasm
; 64-bit NASM example for NwOS.
bits 64
default rel

section .text
global _start

_start:
    mov rax, 1             ; write
    mov rdi, 1             ; stdout
    lea rsi, [rel message]
    mov rdx, message_len
    syscall

    mov rax, 60            ; exit
    xor rdi, rdi
    syscall

section .rodata
message: db "Hello from NASM", 10
message_len equ $ - message
```

Assemble it to a relocatable object:

```text
nasm -f elf64 /home/nasm/hello64.asm -o /home/nasm/hello64.o
```

NwOS links objects itself. Use `link` with a `.nwo` output for the compact
NWO64 format, or a `.elf` output for a normal Linux-compatible ELF64
executable:

```text
link hello64.o -o hello64.nwo
run hello64.nwo

link hello64.o -o hello64.elf
run hello64.elf
```

Several objects may be linked together, and the linker resolves global
symbols between them:

```text
link start.o message.o -o hello.elf
```

The built-in linker understands the relocations NASM normally emits for
64-bit code, including absolute 64-bit and 32-bit addresses and PC-relative
`call`/`jump` relocations. For more control on a development machine you can
still use `ld` or `clang`, but it is not required.

## Linking objects

`link` has two modes:

```text
link <file.set> [...] <file.nw> [...] -o <file.nwo>   NwC sources
link <file.o> [...] -o <file.nwo|file.elf>            native objects
```

Native `.o` inputs cannot be mixed with `.set` or `.nw` inputs in one
command. `.nwo` output records the absolute relocations and lets the NWO64
loader choose the final base address. `.elf` output is linked at `0x400000`
and runs through the generic ELF64 loader.

## Debugging assembler output

The listing file shows addresses, emitted bytes and the source line:

```text
nasm -f bin hello.asm -o hello.bin -l hello.lst
cat hello.lst
```

If NASM reports an error, read the first message first. It usually names the
line and the exact token that failed.

Common beginner errors:

- `instruction not supported in 64-bit mode` - the encoding is invalid; use
  the 64-bit register or instruction form.
- `symbol 'x' not defined` - a label is misspelled or defined in another
  section/file.
- `invalid combination of opcode and operands` - the operand widths differ;
  use matching sizes such as `mov eax, ebx`, not `mov eax, rbx`.
- `parser: instruction expected` - an instruction was written where NASM
  expected a directive, or a comma is missing.
- A boot sector that does not boot - check `bits 16`, `org 0x7C00`, the
  `0xAA55` signature, and that the file is exactly 512 bytes.

## Style tips

- Put `bits 64` / `default rel` at the top of 64-bit files.
- Keep one conceptual operation per line and align comments.
- Use named constants with `equ` instead of magic numbers.
- Prefer `xor eax, eax` over `mov eax, 0` when the flags do not matter.
- Keep the stack 16-byte aligned around calls.
- Reassemble and inspect with `hexview` after changing a binary format.
