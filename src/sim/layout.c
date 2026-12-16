/* The default layout, ui/layout/main.jsonc, as ui_layout_default[]: the
 * file and a NUL, as ui/layout_default.S has it on the radio (here in C,
 * so the PC's assembler marks the stack as not executable). */
__asm__(".section .rodata\n"
        ".global ui_layout_default\n"
        "ui_layout_default:\n"
        ".incbin \"ui/layout/main.jsonc\"\n"
        ".byte 0\n"
        ".previous\n");
