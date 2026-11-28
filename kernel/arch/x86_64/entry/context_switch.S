#include <kernel/regs.h>

.globl load_next_task
.type load_next_task, @function
load_next_task:
    # Load manually pushed registers
    movq TASK_CONTEXT_R15(%rdi), %r15     
    movq TASK_CONTEXT_R14(%rdi), %r14     
    movq TASK_CONTEXT_R13(%rdi), %r13     
    movq TASK_CONTEXT_R12(%rdi), %r12     
    movq TASK_CONTEXT_R11(%rdi), %r11     
    movq TASK_CONTEXT_R10(%rdi), %r10     
    movq TASK_CONTEXT_R9(%rdi), %r9      
    movq TASK_CONTEXT_R8(%rdi), %r8      
    movq TASK_CONTEXT_RBP(%rdi), %rbp    
    movq TASK_CONTEXT_RSI(%rdi), %rsi   
    movq TASK_CONTEXT_RDX(%rdi), %rdx  
    movq TASK_CONTEXT_RCX(%rdi), %rcx  
    movq TASK_CONTEXT_RBX(%rdi), %rbx 
    movq TASK_CONTEXT_RAX(%rdi), %rax

    pushq TASK_CONTEXT_SS(%rdi) # SS - if needed
    pushq TASK_CONTEXT_STACK_PTR(%rdi) # RSP - if needed
    pushq TASK_CONTEXT_RFLAGS(%rdi) # RFLAGS    
    pushq TASK_CONTEXT_CS(%rdi) # CS  
    pushq TASK_CONTEXT_RIP(%rdi) # RIP     
    
    movq TASK_CONTEXT_RDI(%rdi), %rdi    
    
    iretq

.globl build_iretq_frame 
.type build_iretq_frame, @function
build_iretq_frame:
    pushq TASK_CONTEXT_SS(%rdi) # SS - if needed
    pushq TASK_CONTEXT_STACK_PTR(%rdi) # RSP - if needed
    pushq TASK_CONTEXT_RFLAGS(%rdi) # RFLAGS    
    pushq TASK_CONTEXT_CS(%rdi) # CS  
    pushq TASK_CONTEXT_RIP(%rdi) # RIP     
    
    iretq

