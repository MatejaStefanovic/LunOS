#include <kernel/isr_handler.h>
#include <kernel/idt_init.h>
#include <kernel/klogging.h>
#include <kernel/halt.h>
#include <kernel/memmgr.h>
#include <kernel/scheduler.h>
#include <kernel/apic.h>
#include <kernel/msr.h>
#ifdef CONFIG_SELFTEST
#include <tests/ktest.h>
#endif

static const char *const exception_names[IDT_EXCEPTION_COUNT] = {
    "Divide Error (#DE)",
    "Debug (#DB)",
    "Non-Maskable Interrupt (NMI)",
    "Breakpoint (#BP)",
    "Overflow (#OF)",
    "Bound Range Exceeded (#BR)",
    "Invalid Opcode (#UD)",
    "Device Not Available (#NM)",
    "Double Fault (#DF)",
    "Coprocessor Segment Overrun",
    "Invalid TSS (#TS)",
    "Segment Not Present (#NP)",
    "Stack-Segment Fault (#SS)",
    "General Protection Fault (#GP)",
    "Page Fault (#PF)",
    "Reserved (15)",
    "x87 Floating-Point Error (#MF)",
    "Alignment Check (#AC)",
    "Machine Check (#MC)",
    "SIMD Floating-Point Error (#XM)",
    "Virtualization Exception (#VE)",
    "Control Protection (#CP)",
    "Reserved (22)",
    "Reserved (23)",
    "Reserved (24)",
    "Reserved (25)",
    "Reserved (26)",
    "Reserved (27)",
    "Hypervisor Injection (#HV)",
    "VMM Communication (#VC)",
    "Security Exception (#SX)",
    "Reserved (31)",
};

static void decode_page_fault_error(uint64_t err_code) {
    kprintf("Error code: 0x%lx\n", err_code);

    if (err_code & PF_PRESENT)
        kprintf(" - Protection Violation (page present) -\n");
    else
        kprintf(" - Page Not Present -\n");

    if (err_code & PF_WRITE)
        kprintf(" - Fault caused by Write -\n");
    else
        kprintf(" - Fault caused by Read -\n");

    if (err_code & PF_USER)
        kprintf(" - Fault in User Mode -\n");
    else
        kprintf(" - Fault in Supervisor Mode -\n");

    if (err_code & PF_RESERVED)
        kprintf(" - Reserved Bit Violation -\n");

    if (err_code & PF_INSTR)
        kprintf(" - Instruction Fetch Fault -\n");
}

// Prints everything known about the exception and stops this CPU
__attribute__((noreturn))
static void fatal_exception(struct interrupt_frame *fr){
    // Per CPU data needs a GS base, a fault before it's set (or one that
    // broke it) would fault again in here
    bool percpu_ready = rdmsr(MSR_GS_BASE) != 0;
    struct task *current = percpu_ready ? get_current_task() : NULL;

    if(percpu_ready)
        KERROR("%s, vector %lu, on CPU %u\n",
               exception_names[fr->int_no], fr->int_no, get_current_core_id());
    else
        KERROR("%s, vector %lu, GS base not set (CPU unknown)\n",
               exception_names[fr->int_no], fr->int_no);

    if(fr->int_no == EXCEPTION_PAGE_FAULT){
        kprintf("Faulting address (CR2): 0x%lx, in %s space\n", fr->cr2,
                fr->cr2 >= KERNEL_SPACE_START ? "kernel" : "user");
        decode_page_fault_error(fr->err_code);
    } else {
        kprintf("Error code: 0x%lx\n", fr->err_code);
    }

    kprintf("RIP: 0x%lx  CS: 0x%lx  RFLAGS: 0x%lx\n", fr->rip, fr->cs, fr->rflags);
    kprintf("RSP: 0x%lx  SS: 0x%lx\n", fr->rsp, fr->ss);
    kprintf("RAX: 0x%lx  RBX: 0x%lx  RCX: 0x%lx\n", fr->rax, fr->rbx, fr->rcx);
    kprintf("RDX: 0x%lx  RSI: 0x%lx  RDI: 0x%lx\n", fr->rdx, fr->rsi, fr->rdi);
    kprintf("RBP: 0x%lx  R8:  0x%lx  R9:  0x%lx\n", fr->rbp, fr->r8, fr->r9);
    kprintf("R10: 0x%lx  R11: 0x%lx  R12: 0x%lx\n", fr->r10, fr->r11, fr->r12);
    kprintf("R13: 0x%lx  R14: 0x%lx  R15: 0x%lx\n", fr->r13, fr->r14, fr->r15);

    if(current)
        kprintf("Task: pid %u at %p\n", current->pid, current);
    else
        kprintf("Task: none\n");

#ifdef CONFIG_SELFTEST
    kprintf("Test running: %s\n", ktest_current_name());
    ktest_exit(1);
#endif
    __asm__ __volatile__("cli");
    hcf();
    __builtin_unreachable();
}

static void isr14_page_fault(struct interrupt_frame *fr){
    // Temporary until user space is added
    fatal_exception(fr);
}

static void isr3_breakpoint(struct interrupt_frame *fr){
    kprintf("Breakpoint at 0x%lx on CPU %u\n", fr->rip, get_current_core_id());
}

static void save_task_context(struct interrupt_frame *fr){
    struct task *current = get_current_task();
    if(!current)
        return;

    struct task_context *ctx = &current->cpu_context;
    ctx->r15 = fr->r15;
    ctx->r14 = fr->r14;
    ctx->r13 = fr->r13;
    ctx->r12 = fr->r12;
    ctx->r11 = fr->r11;
    ctx->r10 = fr->r10;
    ctx->r9 = fr->r9;
    ctx->r8 = fr->r8;
    ctx->rbp = fr->rbp;
    ctx->rdi = fr->rdi;
    ctx->rsi = fr->rsi;
    ctx->rdx = fr->rdx;
    ctx->rcx = fr->rcx;
    ctx->rbx = fr->rbx;
    ctx->rax = fr->rax;
    ctx->rip = fr->rip;
    ctx->cs = fr->cs;
    ctx->rflags = fr->rflags;
    ctx->stack_ptr = fr->rsp;
    ctx->ss = fr->ss;
}

// Returning from here resumes the interrupted code
void isr_dispatch(struct interrupt_frame *fr){
    switch (fr->int_no){
        // 0 - 32 - Exception handlers
        case EXCEPTION_BREAKPOINT:
            isr3_breakpoint(fr);
            break;
        case EXCEPTION_PAGE_FAULT:
            isr14_page_fault(fr);
            break;
        // IRQ handlers
        case APIC_TIMER_VECTOR:
            save_task_context(fr);
            apic_timer_handler();
            break;
        default:
            if(fr->int_no < IDT_EXCEPTION_COUNT)
                fatal_exception(fr);
            KERROR("Unexpected interrupt vector %lu\n", fr->int_no);
            break;
    }
}
