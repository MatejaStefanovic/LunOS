#include <kernel/gdt_init.h>
#include <kernel/idt_init.h>
#include <kernel/framebuffer.h>
#include <kernel/tty.h>
#include <kernel/klogging.h>
#include <kernel/vmm.h>
#include <kernel/pmm.h>
#include <kernel/apic.h>
#include <kernel/timer.h>
#include <kernel/smp.h>
#include <kernel/scheduler.h>
#include <kernel/halt.h>
#include <kernel/serial.h>

#ifdef CONFIG_SELFTEST
#include <tests/ktest.h>
#include <kernel/task_manager.h>
#endif

// Set the base revision to 3
__attribute__((used, section(".limine_requests")))
static volatile LIMINE_BASE_REVISION(3);

void _start(void);
void _start(void) {
    serial_init();

    if(!LIMINE_BASE_REVISION_SUPPORTED) {
        hcf();
    }
    if(fb_init() != 0)
        hcf();

    fb_clear(TTY_COLOR_BLACK);
    terminal_initialize(TTY_DEFAULT_FG, TTY_DEFAULT_BG);
    KSUCCESS("Terminal initialized properly\n");

    init_gdt(0);
    init_bsp_percpu_data();
    init_idt();
    // Before anything measures time, test builds included
    calibrate_cpu_timing();

    buddy_allocator_init();
    slab_allocator_init();

    if(vmm_init() != 0)
        KERROR("Failed to initialize virtual memory manager\n");
    else
        KSUCCESS("Virtual memory manager initialized properly\n");

#ifdef CONFIG_SELFTEST
    kprintf("\n=== SELFTEST build: running kernel tests ===\n");
    ktest_run_phase(KTEST_EARLY);
#endif
   
    apic_global_init();
    apic_timer_register_handler();
    reload_idt();
    
    scheduler_init();
    
#ifdef CONFIG_SELFTEST
    create_and_schedule_kernel_task(ktest_late_task);
#endif
 
    smp_init(); 
    
    while(1)
        __asm__ __volatile__("pause");
}

