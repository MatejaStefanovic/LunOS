#include <kernel/regs.h>
#include <kernel/gdt_init.h>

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

isr_common_stub:
    # Stack layout on entry:
    # 0(%rsp)  -> int_no
    # 8(%rsp)  -> err_code
    # 16(%rsp) -> rip
    # 24(%rsp) -> cs
    # 32(%rsp) -> rflags
    # 40(%rsp) -> rsp
    # 48(%rsp) -> ss
    # In 64-bit mode the CPU always pushes rsp and ss, regardless if
    # a privilege level change happened or not

    pushq %rax
    pushq %rbx
    pushq %rcx
    pushq %rdx
    pushq %rsi
    pushq %rdi
    pushq %rbp
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15

    # Read cr2 right away, a fault in the handler would overwrite it
    movq %cr2, %rax
    pushq %rax
    subq $8, %rsp           # alignment padding, see struct interrupt_frame

    movq %rsp, %rdi         # Pass the frame as first argument
    call isr_dispatch

    # isr_dispatch returned
    addq $16, %rsp          # padding and cr2
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rbp
    popq %rdi
    popq %rsi
    popq %rdx
    popq %rcx
    popq %rbx
    popq %rax
    addq $16, %rsp          # int_no and err_code
    iretq

# Table of the exception stub addresses (isr0..isr31)
.section .rodata
.align 8
.global isr_stub_table
isr_stub_table:
.irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    .quad isr\n
.endr
