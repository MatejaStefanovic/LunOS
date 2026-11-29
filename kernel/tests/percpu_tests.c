#include <tests/ktest.h>
#include <kernel/smp.h>
#include <kernel/scheduler.h>
#include <kernel/task_manager.h>
#include <kernel/klogging.h>
#include <kernel/limine_requests.h>

#define WORKER_TIMEOUT_MS 5000

// xAPIC id from CPUID leaf 1, enough while there are fewer than 256 CPUs
static uint32_t cpuid_lapic_id(void){
    uint32_t eax = 1, ebx, ecx = 0, edx;
    __asm__ __volatile__("cpuid" : "+a"(eax), "=b"(ebx), "+c"(ecx), "=d"(edx));
    return ebx >> 24;
}

KTEST(percpu_bsp_is_cpu_0, KTEST_EARLY) {
    KTEST_ASSERT_EQ(get_current_core_id(), 0);
    KTEST_ASSERT_EQ(this_cpu(), get_percpu_data(0));
    KTEST_ASSERT_EQ(percpu_read(lapic_id), cpuid_lapic_id());
}

// APs get ids 1, 2, ... in the order Limine lists them, skipping the BSP
KTEST(percpu_ids_follow_limine_order, KTEST_LATE) {
    struct limine_smp_response *mp_response = get_smp_request()->response;
    KTEST_ASSERT_NE(mp_response, NULL);

    int next_cpu_id = 1;
    for(uint64_t i = 0; i < mp_response->cpu_count; i++){
        struct limine_smp_info *info = mp_response->cpus[i];
        int id = info->lapic_id == mp_response->bsp_lapic_id ? 0 : next_cpu_id++;
        if(id >= total_cpus)
            continue;

        struct percpu_data *cpu = get_percpu_data(id);
        KTEST_ASSERT_EQ(cpu->self, cpu);
        KTEST_ASSERT_EQ(cpu->cpu_id, id);
        KTEST_ASSERT_EQ(cpu->lapic_id, info->lapic_id);
    }
}

// Each CPU must see its own slot through GS, checked against the hardware
static struct ktest_workers percpu_workers;

static void percpu_check_worker(void){
    ktest_task_start(&percpu_workers);
    uint32_t id = get_current_core_id();

    if(this_cpu() != get_percpu_data(id))
        KERROR("CPU %u: GS points at another CPU's data\n", id);
    if(percpu_read(lapic_id) != cpuid_lapic_id())
        KERROR("CPU %u: lapic_id %u, CPUID says %u\n", id, percpu_read(lapic_id), cpuid_lapic_id());
    if(percpu_read(current_task)->cpu_id != (int)id)
        KERROR("CPU %u: current task belongs to CPU %d\n", id, percpu_read(current_task)->cpu_id);
    ktest_task_finish(&percpu_workers);
}

KTEST(percpu_each_cpu_sees_its_own_data, KTEST_LATE) {
    int cpus = ktest_cpu_count();
    ktest_workers_reset(&percpu_workers);

    for(int cpu = 0; cpu < cpus; cpu++)
        KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(percpu_check_worker, cpu), NULL);
    KTEST_ASSERT(ktest_wait_for_workers(&percpu_workers, WORKER_TIMEOUT_MS));
}
