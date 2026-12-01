#include <tests/ktest.h>
#include <kernel/kstack.h>
#include <kernel/tasks.h>
#include <kernel/task_manager.h>
#include <kernel/scheduler.h>
#include <kernel/vmm.h>
#include <kernel/timer.h>
#include <kernel/atomic.h>
#include <kernel/klogging.h>

#define STACK_PAGES     (KERNEL_STACK_SIZE / PAGE_SIZE)
#define FREE_TIMEOUT_MS 2000

static volatile uint64_t seen_base;
static volatile bool layout_checked;

// Checks the stack it's running on, failures are KERRORs
static void stack_layout_worker(void){
    struct task *self = get_current_task();
    uint64_t base = (uint64_t)self->kernel_stack_base;
    uint64_t rsp;
    __asm__ __volatile__("movq %%rsp, %0" : "=r"(rsp));
    struct addr_space *kernel_as = get_kernel_as();

    if(base % PAGE_SIZE != 0 || base < KERNEL_STACK_REGION)
        KERROR("Stack base 0x%lx isn't a page in the stack region\n", base);
    if(rsp < base || rsp >= base + KERNEL_STACK_SIZE)
        KERROR("rsp 0x%lx isn't on the task's stack at 0x%lx\n", rsp, base);
    if(vmm_is_mapped(kernel_as, base - PAGE_SIZE))
        KERROR("Guard page below 0x%lx is mapped\n", base);
    for(int page = 0; page < STACK_PAGES; page++)
        if(!vmm_is_mapped(kernel_as, base + (uint64_t)page * PAGE_SIZE))
            KERROR("Stack page %d at 0x%lx isn't mapped\n", page, base);
    if(!kernel_stack_is_guard(base - 8) || kernel_stack_is_guard(rsp))
        KERROR("Guard check is wrong around 0x%lx\n", base);

    seen_base = base;
    compiler_barrier();
    layout_checked = true;
}

static bool wait_for_layout(void){
    uint64_t deadline = get_cpu_cycles() + FREE_TIMEOUT_MS * (timer_get_cycles_per_10ms() / 10);
    while(!layout_checked && get_cpu_cycles() < deadline)
        schedule();
    return layout_checked;
}

// Waits until the stack's pages are unmapped, i.e. the task was freed
static bool wait_for_unmap(uint64_t base){
    uint64_t deadline = get_cpu_cycles() + FREE_TIMEOUT_MS * (timer_get_cycles_per_10ms() / 10);
    while(vmm_is_mapped(get_kernel_as(), base)){
        if(get_cpu_cycles() > deadline)
            return false;
        schedule();
    }
    return true;
}

KTEST(kstack_has_guard_page_and_is_freed, KTEST_LATE) {
    layout_checked = false;
    KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(stack_layout_worker, 0), NULL);
    KTEST_ASSERT(wait_for_layout());

    uint64_t base = seen_base;
    KTEST_ASSERT(wait_for_unmap(base));
    for(int page = 0; page < STACK_PAGES; page++)
        KTEST_ASSERT(!vmm_is_mapped(get_kernel_as(), base + (uint64_t)page * PAGE_SIZE));
}

// The lowest free slot is handed out, so a freed slot is used again
KTEST(kstack_slot_is_reused_after_exit, KTEST_LATE) {
    layout_checked = false;
    KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(stack_layout_worker, 0), NULL);
    KTEST_ASSERT(wait_for_layout());
    uint64_t first_base = seen_base;
    KTEST_ASSERT(wait_for_unmap(first_base));

    layout_checked = false;
    KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(stack_layout_worker, 0), NULL);
    KTEST_ASSERT(wait_for_layout());
    KTEST_ASSERT_EQ(seen_base, first_base);
}
