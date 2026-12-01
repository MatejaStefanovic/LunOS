#ifndef __KERNEL_KSTACK_H
#define __KERNEL_KSTACK_H

#include <stdint.h>
#include <stdbool.h>

// First page of each kernel slot is the guard page
#define KERNEL_STACK_REGION     0xFFFFFE0000000000UL    // PML4 - 508
#define KERNEL_STACK_SLOT_SIZE  (32 * 1024)
#define KERNEL_STACK_SLOTS      4096


// Must run on the CPU that used the stack, only its TLB is flushed
void kernel_stack_free(void *base);
void *kernel_stack_alloc(void);
bool kernel_stack_is_guard(uint64_t addr);

#endif
