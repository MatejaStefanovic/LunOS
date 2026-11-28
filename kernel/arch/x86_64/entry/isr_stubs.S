#include <kernel/regs.h>
#include <kernel/gdt_init.h>

#define FRAME_INT_NO    0
#define FRAME_ERR_CODE  8
#define FRAME_RIP       16
#define FRAME_CS        24
#define FRAME_RFLAGS    32
#define FRAME_RSP       40
#define FRAME_SS        48

.section .text

.macro ISR_NOERR n
.global isr\n
isr\n:
    pushq $0            # Fake error code (0)
    pushq $\n           # Interrupt number (n)
    jmp isr_common_stub # Jump to common handler
.endm

.macro ISR_ERR n
.global isr\n
isr\n:
    pushq $\n           # Interrupt number (n)
    jmp isr_common_stub # Jump to common handler
.endm

# Define stubs for exceptions (0-31)
ISR_NOERR 0
ISR_NOERR 1
ISR_NOERR 2
ISR_NOERR 3
ISR_NOERR 4
ISR_NOERR 5
ISR_NOERR 6
ISR_NOERR 7
ISR_ERR 8
ISR_NOERR 9
ISR_ERR 10
ISR_ERR 11
ISR_ERR 12
ISR_ERR 13
ISR_ERR 14     # Page Fault (has real error code)
ISR_NOERR 15
ISR_NOERR 16
ISR_NOERR 17
ISR_NOERR 18
ISR_NOERR 19
ISR_NOERR 20
ISR_NOERR 21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_NOERR 29
ISR_NOERR 30
ISR_NOERR 31

# We're in the IRQ territory now
ISR_NOERR 64

.extern __percpu_current_task

isr_common_stub:
    # Save rax temporarily
    pushq %rax

    # Get current CPU ID from GS segment
    movl %gs:[0], %eax         # Get CPU ID (32-bit)
    # Note: we automatically zero extend to rax

    # __percpu_current_task[MAXCORES] is an array of
    # pointers to task struct, therefore we can simply
    # move across that array with rax * sizeof(task*) which is 8
    # by design task->cpu_context is at offset 0 which means that
    # after getting the correct task from the percpu array we immediately
    # get a pointer to cpu_context

    movq __percpu_current_task(, %rax, 8), %rax # ptr to cpu_context of a task

    movq %r15, TASK_CONTEXT_R15(%rax)
    movq %r14, TASK_CONTEXT_R14(%rax)
    movq %r13, TASK_CONTEXT_R13(%rax)
    movq %r12, TASK_CONTEXT_R12(%rax)
    movq %r11, TASK_CONTEXT_R11(%rax)
    movq %r10, TASK_CONTEXT_R10(%rax)
    movq %r9,  TASK_CONTEXT_R9(%rax)
    movq %r8,  TASK_CONTEXT_R8(%rax)

    movq %rbp, TASK_CONTEXT_RBP(%rax)
    movq %rdi, TASK_CONTEXT_RDI(%rax)
    movq %rsi, TASK_CONTEXT_RSI(%rax)
    movq %rdx, TASK_CONTEXT_RDX(%rax)
    movq %rcx, TASK_CONTEXT_RCX(%rax)
    movq %rbx, TASK_CONTEXT_RBX(%rax)

    # We already saved rcx into our tasks context so it's fine to do this:
    popq %rcx # This now has our rax value put into it

    movq %rcx, TASK_CONTEXT_RAX(%rax)    # Save our original rax

    movq FRAME_RIP(%rsp), %rcx     # Get RIP from stack
    movq %rcx, TASK_CONTEXT_RIP(%rax)

    movq FRAME_RFLAGS(%rsp), %rcx  # Ger rflags from stack
    movq %rcx, TASK_CONTEXT_RFLAGS(%rax)

    movq FRAME_CS(%rsp), %rcx      # Get CS from stack
    movq %rcx, TASK_CONTEXT_CS(%rax)

    movq FRAME_RSP(%rsp), %rcx     # Get RSP from stack
    movq %rcx, TASK_CONTEXT_STACK_PTR(%rax)

    movq FRAME_SS(%rsp), %rcx      # Get SS from stack
    movq %rcx, TASK_CONTEXT_SS(%rax)

    # Stack layout right now:
    # 0(%rsp)  -> int_no
    # 8(%rsp)  -> err_code
    # 16(%rsp) -> rip
    # 24(%rsp) -> cs
    # 32(%rsp) -> rflags
    # 40(%rsp) -> rsp
    # 48(%rsp) -> ss
    # In 64-bit mode the CPU always pushes rsp and ss, regardless if
    # a privilege level change happened or not

    # int_no and err_code are already on top of the stack in the order
    # struct interrupt_frame expects, so pushing cr2 completes the struct
    # in place and alignment to 16 bytes reqired by the ABI is kept
    # 40 + 8 err_code + 8 int_no + 8 cr2 = 64 bytes
    
    # Get cr2 for page faults:
    movq %cr2, %rcx
    pushq %rcx

    movq %rsp, %rdi      # Pass stack pointer as first argument
    call isr_dispatch

    # isr_dispatch only returns if the handler neither scheduled nor halted,
    # returning to the interrupted code isn't supported yet so stop this CPU
1:
    cli
    hlt
    jmp 1b

# Table of the exception stub addresses (isr0..isr31)
.section .rodata
.align 8
.global isr_stub_table
isr_stub_table:
.irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    .quad isr\n
.endr
