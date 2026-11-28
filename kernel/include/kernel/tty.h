#ifndef __KERNEL_TTY_H
#define __KERNEL_TTY_H

#define TAB_WIDTH 8

// 0xRRGGBB framebuffer colors
#define TTY_COLOR_BLACK     0x000000
#define TTY_COLOR_WHITE     0xFFFFFF
#define TTY_COLOR_DARK_BLUE 0x000035
#define TTY_COLOR_GREEN     0x00FF00
#define TTY_COLOR_YELLOW    0xFFFF00
#define TTY_COLOR_RED       0xFF0000

#define TTY_DEFAULT_FG      TTY_COLOR_WHITE
#define TTY_DEFAULT_BG      TTY_COLOR_DARK_BLUE
#include <stdint.h>
#include <stddef.h>

struct term_cell_t {
    char ch;
    uint32_t fg;
    uint32_t bg;
};

void get_screen_dimensions(void);
void terminal_initialize(uint32_t fg, uint32_t bg);
void terminal_putchar(struct term_cell_t c);
void terminal_write(const char* data, size_t size);
void terminal_writestring(const char* data);
void terminal_scroll(void);
void terminal_newline(void);
void terminal_clear(void);
void terminal_setcolor(uint32_t fg_color, uint32_t bg_color);
void terminal_render(void);

#endif
