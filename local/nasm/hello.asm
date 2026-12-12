; Minimal NASM example for NwOS.
; Assemble with: nasm -f bin /home/nasm/hello.asm -o /home/nasm/hello.bin
bits 16
org 0x7C00

start:
    mov ax, 0x1234
    jmp $

times 510 - ($ - $$) db 0
dw 0xAA55
