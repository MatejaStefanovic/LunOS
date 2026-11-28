#ifndef __KERNEL_SERIAL_H
#define __KERNEL_SERIAL_H

#include <stddef.h>
#include <stdbool.h>

// 16550 UART on COM1, polled output only
bool serial_init(void);
void serial_putchar(char c);
void serial_write(const char *data, size_t size);
void serial_writestring(const char *data);

#endif
