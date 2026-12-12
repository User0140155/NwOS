; BookLang example: NASM 64-bit source for NwOS.
;
; Assemble to a relocatable object:
;   nasm -f elf64 hello.asm -o hello.o
;
; Link it with the NwOS linker:
;   link hello.o -o hello.nwo
;   run hello.nwo
; or produce a normal ELF64 executable:
;   link hello.o -o hello.elf
;   run hello.elf
;
; Syscall numbers follow the Linux-compatible NwOS layer:
;   rax = 1  write(fd, buffer, length)
;   rax = 60 exit(status)

bits 64
default rel

section .text
global _start

_start:
    mov rax, 1                  ; write
    mov rdi, 1                  ; stdout
    lea rsi, [rel message]      ; buffer address
    mov rdx, message_len        ; byte count
    syscall

    mov rax, 60                 ; exit
    xor rdi, rdi                ; status 0
    syscall

section .rodata
message: db "Hello from BookLang", 10
message_len equ $ - message
