#ifndef __KERNEL_ISR_DISPATCHER_H
#define __KERNEL_ISR_DISPATCHER_H

#include <kernel/regs.h> 
#include <stdint.h>

#define KERNEL_SPACE_START 0xFFFF800000000000

// isr0..isr31 are reached through isr_stub_table (idt_init.h)
extern void isr64(void);    // APIC timer (APIC_TIMER_VECTOR)

extern void build_iretq_frame(struct task_context*);

void isr_dispatch(struct interrupt_frame *fr);
void print_check(void);

#endif
