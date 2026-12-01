#include <kernel/regs.h>

# void context_switch(struct task_context *prev, struct task_context *next)
.globl context_switch
.type context_switch, @function
context_switch:
    movq %rbx, TASK_CONTEXT_RBX(%rdi)
    movq %rbp, TASK_CONTEXT_RBP(%rdi)
    movq %r12, TASK_CONTEXT_R12(%rdi)
    movq %r13, TASK_CONTEXT_R13(%rdi)
    movq %r14, TASK_CONTEXT_R14(%rdi)
    movq %r15, TASK_CONTEXT_R15(%rdi)

    movq (%rsp), %rax
    movq %rax, TASK_CONTEXT_RIP(%rdi)
    leaq 8(%rsp), %rax
    movq %rax, TASK_CONTEXT_STACK_PTR(%rdi)

    movq TASK_CONTEXT_RBX(%rsi), %rbx
    movq TASK_CONTEXT_RBP(%rsi), %rbp
    movq TASK_CONTEXT_R12(%rsi), %r12
    movq TASK_CONTEXT_R13(%rsi), %r13
    movq TASK_CONTEXT_R14(%rsi), %r14
    movq TASK_CONTEXT_R15(%rsi), %r15
    movq TASK_CONTEXT_STACK_PTR(%rsi), %rsp
    jmpq *TASK_CONTEXT_RIP(%rsi)

# Setup trampoline which calls the tasks function
.globl task_entry_trampoline
.type task_entry_trampoline, @function
task_entry_trampoline:
    # The case where a tasks first context switch is from a
    # prev task that is not dead or simply:
    # If the previous task is dead (set in schedule)
    # reap it immediately
    call reap_dead_task
    sti
    call *%rbx
    
    # Task returned, set exit_code to 0
    xorl %edi, %edi  # zeroes the 32 higher bits i.e. rdi = 0
    call task_exit
    ud2
