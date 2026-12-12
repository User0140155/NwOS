; 64-bit NASM example for NwOS.
; Assemble with: nasm -f elf64 /home/nasm/hello64.asm -o /home/nasm/hello64.o
; Link with:      link /home/nasm/hello64.o -o /home/nasm/hello64.elf
bits 64
default rel

section .text
global _start
_start:
    mov rax, 60
    xor rdi, rdi
    syscall

section .data
message: db "Hello from NASM", 10
message_len equ $ - message
