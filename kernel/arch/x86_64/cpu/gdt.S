#include <kernel/gdt_init.h>

.section .text
.global reload_gdt
.type reload_gdt, @function

# void reload_gdt(const struct gdt_ptr *gdtr)
reload_gdt:
    lgdt (%rdi)

    pushq $KERNEL_CODE_SELECTOR
    lea 1f(%rip), %rax
    pushq %rax
    lretq                        # Far return to set CS

1:
    mov $KERNEL_DATA_SELECTOR, %eax
    mov %eax, %ds
    mov %eax, %es
    mov %eax, %ss
    mov %eax, %fs
    mov %eax, %gs

    ret
