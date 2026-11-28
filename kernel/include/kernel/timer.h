#ifndef __KERNEL_TIMER_H
#define __KERNEL_TIMER_H

#include <stdint.h>

// Read the CPU timestamp counter
static inline uint64_t get_cpu_cycles(void) {
    uint32_t lo, hi;
    __asm__ __volatile__("rdtsc" : "=a" (lo), "=d" (hi));
    return ((uint64_t)hi << 32) | lo;
}

void cpu_wait_10ms(void);
uint64_t timer_get_cycles_per_10ms(void);

#endif
