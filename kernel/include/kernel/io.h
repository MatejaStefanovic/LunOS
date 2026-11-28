#ifndef __KERNEL_IO_H
#define __KERNEL_IO_H

#include <stdint.h>

// x86 port I/O helpers, static inline so every caller gets
// the single instruction instead of a function call
static inline void outb(uint16_t port, uint8_t val){
    __asm__ __volatile__("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port){
    uint8_t ret;
    __asm__ __volatile__("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

// Writing to port 0x80 (POST code port, unused) takes roughly 1us
// which gives slow devices like the PIC time to process a command
static inline void io_wait(void){
    __asm__ __volatile__("outb %%al, $0x80" : : "a"(0));
}

#endif
