#ifndef __KERNEL_MSR_H
#define __KERNEL_MSR_H

#include <stdint.h>

// Model specific register numbers (these are register names, not addresses)
#define MSR_GS_BASE     0xC0000101

// wrmsr takes the register number in ecx and the 64-bit value split
// into edx (high 32 bits) and eax (low 32 bits)
static inline void wrmsr(uint32_t msr, uint64_t value){
    __asm__ __volatile__("wrmsr"
            :
            : "c"(msr), "a"((uint32_t)value), "d"((uint32_t)(value >> 32)));
}

#endif
