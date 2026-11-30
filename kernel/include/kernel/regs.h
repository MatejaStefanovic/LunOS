#ifndef __KERNEL_REGISTERS_H
#define __KERNEL_REGISTERS_H

// RFLAGS bits
#define RFLAGS_RESERVED     (1 << 1)    // Bit 1 is reserved and must always be 1
#define RFLAGS_IF           (1 << 9)    // Interrupt enable flag

// Byte offsets of each field in struct task_context
#define TASK_CONTEXT_RBX        0
#define TASK_CONTEXT_RBP        8
#define TASK_CONTEXT_R12        16
#define TASK_CONTEXT_R13        24
#define TASK_CONTEXT_R14        32
#define TASK_CONTEXT_R15        40
#define TASK_CONTEXT_STACK_PTR  48
#define TASK_CONTEXT_RIP        56

#ifndef __ASSEMBLER__

#include <stdint.h>
#include <stddef.h>

// Built on the stack by isr_common_stub, lowest address first
struct interrupt_frame { 
    uint64_t alignment;     // keeps the stack 16 byte aligned for the C call
    uint64_t cr2;
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t int_no;
    uint64_t err_code;
    // Pushed by the CPU, always all 5 in 64-bit mode
    uint64_t rip, cs, rflags, rsp, ss;
};

// The CPU aligns RSP to 16 bytes before pushing its frame, so the frame
// size must be a multiple of 16 for the stack to stay aligned at the call
_Static_assert(sizeof(struct interrupt_frame) % 16 == 0, "interrupt_frame breaks stack alignment");

struct task_context {
    uint64_t rbx, rbp, r12, r13, r14, r15;
    uint64_t stack_ptr;
    uint64_t rip;
};

_Static_assert(offsetof(struct task_context, rbx) == TASK_CONTEXT_RBX, "task_context layout changed, update TASK_CONTEXT_* in regs.h");
_Static_assert(offsetof(struct task_context, rbp) == TASK_CONTEXT_RBP, "task_context layout changed, update TASK_CONTEXT_* in regs.h");
_Static_assert(offsetof(struct task_context, r12) == TASK_CONTEXT_R12, "task_context layout changed, update TASK_CONTEXT_* in regs.h");
_Static_assert(offsetof(struct task_context, r13) == TASK_CONTEXT_R13, "task_context layout changed, update TASK_CONTEXT_* in regs.h");
_Static_assert(offsetof(struct task_context, r14) == TASK_CONTEXT_R14, "task_context layout changed, update TASK_CONTEXT_* in regs.h");
_Static_assert(offsetof(struct task_context, r15) == TASK_CONTEXT_R15, "task_context layout changed, update TASK_CONTEXT_* in regs.h");
_Static_assert(offsetof(struct task_context, stack_ptr) == TASK_CONTEXT_STACK_PTR, "task_context layout changed, update TASK_CONTEXT_* in regs.h");
_Static_assert(offsetof(struct task_context, rip) == TASK_CONTEXT_RIP, "task_context layout changed, update TASK_CONTEXT_* in regs.h");

#endif // __ASSEMBLER__

#endif
