ENTRY(_start)

SECTIONS
{
    . = 16M;
    __kernel_start = .;

    .multiboot_header : ALIGN(8)
    {
        KEEP(*(.multiboot_header))
    }

    .text : ALIGN(16)
    {
        *(.text.start)
        *(.text*)
    }

    .rodata : ALIGN(16)
    {
        *(.rodata*)
    }

    .data : ALIGN(16)
    {
        /* everything except the per-window files listed in .taskdata */
        *(EXCLUDE_FILE(*sys/kernel/nwoloader/*.o *sys/kernel/nwo_loader.o *sys/kernel/gfx3d.o *sys/kernel/engine/*.o *sys/kernel/term/new_line.o *sys/kernel/term/print.o *sys/kernel/term/putchar_os.o *sys/kernel/term/render_view.o *sys/kernel/term/cursor.o *sys/kernel/term/gui_term.o *sys/kernel/input/read_line.o *sys/kernel/input/history_load.o *sys/kernel/shell/*.o *sys/kernel/script/*.o *sys/kernel/Apps/*.o *sys/kernel/games/*.o *sys/kernel/graphics.o) .data EXCLUDE_FILE(*sys/kernel/nwoloader/*.o *sys/kernel/nwo_loader.o *sys/kernel/gfx3d.o *sys/kernel/engine/*.o *sys/kernel/term/new_line.o *sys/kernel/term/print.o *sys/kernel/term/putchar_os.o *sys/kernel/term/render_view.o *sys/kernel/term/cursor.o *sys/kernel/term/gui_term.o *sys/kernel/input/read_line.o *sys/kernel/input/history_load.o *sys/kernel/shell/*.o *sys/kernel/script/*.o *sys/kernel/Apps/*.o *sys/kernel/games/*.o *sys/kernel/graphics.o) .data.*)
    }

    /* Program state that every NwDesk window owns a copy of (desk/desk.c).
       Both ends are 2 MiB aligned so it can be swapped by page mapping. */
    .taskdata : ALIGN(0x200000)
    {
        __task_start = .;
        *sys/kernel/nwoloader/*.o(.data .data.*)
        *sys/kernel/nwo_loader.o(.data .data.*)
        *sys/kernel/gfx3d.o(.data .data.*)
        *sys/kernel/engine/*.o(.data .data.*)
        *sys/kernel/term/new_line.o(.data .data.*)
        *sys/kernel/term/print.o(.data .data.*)
        *sys/kernel/term/putchar_os.o(.data .data.*)
        *sys/kernel/term/render_view.o(.data .data.*)
        *sys/kernel/term/cursor.o(.data .data.*)
        *sys/kernel/term/gui_term.o(.data .data.*)
        *sys/kernel/input/read_line.o(.data .data.*)
        *sys/kernel/input/history_load.o(.data .data.*)
        *sys/kernel/shell/*.o(.data .data.*)
        *sys/kernel/script/*.o(.data .data.*)
        *sys/kernel/Apps/*.o(.data .data.*)
        *sys/kernel/games/*.o(.data .data.*)
        *sys/kernel/graphics.o(.data .data.*)
    }

    .taskbss (NOLOAD) : ALIGN(16)
    {
        __bss_start = .;
        *sys/kernel/nwoloader/*.o(.bss .bss.* COMMON)
        *sys/kernel/nwo_loader.o(.bss .bss.* COMMON)
        *sys/kernel/gfx3d.o(.bss .bss.* COMMON)
        *sys/kernel/engine/*.o(.bss .bss.* COMMON)
        *sys/kernel/term/new_line.o(.bss .bss.* COMMON)
        *sys/kernel/term/print.o(.bss .bss.* COMMON)
        *sys/kernel/term/putchar_os.o(.bss .bss.* COMMON)
        *sys/kernel/term/render_view.o(.bss .bss.* COMMON)
        *sys/kernel/term/cursor.o(.bss .bss.* COMMON)
        *sys/kernel/term/gui_term.o(.bss .bss.* COMMON)
        *sys/kernel/input/read_line.o(.bss .bss.* COMMON)
        *sys/kernel/input/history_load.o(.bss .bss.* COMMON)
        *sys/kernel/shell/*.o(.bss .bss.* COMMON)
        *sys/kernel/script/*.o(.bss .bss.* COMMON)
        *sys/kernel/Apps/*.o(.bss .bss.* COMMON)
        *sys/kernel/games/*.o(.bss .bss.* COMMON)
        *sys/kernel/graphics.o(.bss .bss.* COMMON)
        . = ALIGN(0x200000);
        __task_end = .;
    }

    .bss (NOLOAD) : ALIGN(16)
    {
        *(COMMON)
        *(.bss*)
        __bss_end = .;
    }

    .pagetables (NOLOAD) : ALIGN(4096)
    {
        *(.pagetables)
    }

    .stack (NOLOAD) : ALIGN(16)
    {
        *(.stack)
    }

    __kernel_end = .;

    ASSERT(__kernel_end > __kernel_start, "empty kernel image")
    ASSERT(__kernel_end <= 0x100000000, "kernel image exceeds current 4 GiB identity map")
}