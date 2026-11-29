#include <tests/ktest.h>
#include <kernel/gdt_init.h>
#include <kernel/smp.h>
#include <kernel/task_manager.h>
#include <kernel/klogging.h>

#define WORKER_TIMEOUT_MS 5000

static uint16_t read_cs(void){
    uint16_t cs;
    __asm__ __volatile__("mov %%cs, %0" : "=r"(cs));
    return cs;
}

static uint16_t read_ss(void){
    uint16_t ss;
    __asm__ __volatile__("mov %%ss, %0" : "=r"(ss));
    return ss;
}

static uint16_t read_tr(void){
    uint16_t tr;
    __asm__ __volatile__("str %0" : "=r"(tr));
    return tr;
}

static struct global_descr_table *read_gdt_base(void){
    struct gdt_ptr gdtr;
    __asm__ __volatile__("sgdt %0" : "=m"(gdtr));
    return (struct global_descr_table *)gdtr.base;
}

static uint64_t tss_desc_base(const struct tss_descriptor *desc){
    return (uint64_t)desc->base_lower | ((uint64_t)desc->base_middle << 16) |
           ((uint64_t)desc->base_high << 24) | ((uint64_t)desc->base_upper << 32);
}

// Linux's values, user space sees them in signal frames and ptrace
KTEST(gdt_selectors_match_linux, KTEST_EARLY) {
    KTEST_ASSERT_EQ(KERNEL_CODE_SELECTOR, 0x10);
    KTEST_ASSERT_EQ(KERNEL_DATA_SELECTOR, 0x18);
    KTEST_ASSERT_EQ(USER_DATA_SELECTOR | 3, 0x2b);
    KTEST_ASSERT_EQ(USER_CODE_SELECTOR | 3, 0x33);
    KTEST_ASSERT_EQ(TSS_SELECTOR, 0x40);
}

// What each worker saw, compared across CPUs by the runner
static struct ktest_workers gdt_workers;
DEFINE_PER_CPU(struct global_descr_table *, seen_gdt);
DEFINE_PER_CPU(uint64_t, seen_ist1);

static void gdt_check_worker(void){
    ktest_task_start(&gdt_workers);
    uint32_t id = get_current_core_id();
    struct global_descr_table *gdt = read_gdt_base();
    struct task_state_seg *tss = get_tss(id);

    // Failures are KERRORs, which fail the test through the error count
    if(read_cs() != KERNEL_CODE_SELECTOR || read_ss() != KERNEL_DATA_SELECTOR)
        KERROR("CPU %u: CS 0x%x SS 0x%x\n", id, read_cs(), read_ss());
    if(read_tr() != TSS_SELECTOR)
        KERROR("CPU %u: TR 0x%x\n", id, read_tr());
    if(tss_desc_base(&gdt->tss_desc) != (uint64_t)tss || percpu_read(tss) != tss)
        KERROR("CPU %u: GDT or per CPU data points at another CPU's TSS\n", id);
    if(tss->ist1 == 0 || tss->ist1 % 16 != 0)
        KERROR("CPU %u: bad double fault stack 0x%lx\n", id, tss->ist1);
    if(tss->iomap_base <= gdt->tss_desc.limit_lower)
        KERROR("CPU %u: I/O bitmap inside the TSS, user mode could use ports\n", id);

    __percpu_seen_gdt[id] = gdt;
    __percpu_seen_ist1[id] = tss->ist1;
    ktest_task_finish(&gdt_workers);
}

KTEST(gdt_and_tss_are_per_cpu, KTEST_LATE) {
    int cpus = ktest_cpu_count();
    ktest_workers_reset(&gdt_workers);

    for(int cpu = 0; cpu < cpus; cpu++)
        KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(gdt_check_worker, cpu), NULL);
    KTEST_ASSERT(ktest_wait_for_workers(&gdt_workers, WORKER_TIMEOUT_MS));

    for(int a = 0; a < cpus; a++){
        for(int b = a + 1; b < cpus; b++){
            KTEST_ASSERT_NE(__percpu_seen_gdt[a], __percpu_seen_gdt[b]);
            KTEST_ASSERT_NE(__percpu_seen_ist1[a], __percpu_seen_ist1[b]);
        }
    }
}
