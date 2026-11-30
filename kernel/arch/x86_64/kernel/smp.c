#include <kernel/smp.h>
#include <kernel/gdt_init.h>
#include <kernel/idt_init.h>
#include <kernel/apic.h>
#include <kernel/memutils.h>
#include <kernel/halt.h>
#include <kernel/klogging.h>
#include <kernel/task_manager.h>
#include <kernel/spinlock.h>
#include <kernel/msr.h>
#include <kernel/atomic.h>

DEFINE_PER_CPU(struct percpu_data, cpu_data);
int total_cpus = 1;

static void init_percpu_data(uint32_t processor_id, uint32_t lapic_id) {
    struct percpu_data *cpu = &__percpu_cpu_data[processor_id];
    cpu->self = cpu;
    cpu->cpu_id = processor_id;
    cpu->lapic_id = lapic_id;
    cpu->tss = get_tss(processor_id);
    cpu->current_task = NULL;
    wrmsr(MSR_GS_BASE, (uint64_t)cpu);
}

// Called right after init_gdt at boot so %gs:0
// is valid before any interrupt can happen
void init_bsp_percpu_data(void){
    struct limine_smp_response *mp_response = get_smp_request()->response;
    init_percpu_data(0, mp_response ? mp_response->bsp_lapic_id : 0);
}

struct percpu_data *get_percpu_data(int cpu_id){
    return &__percpu_cpu_data[cpu_id];
}

uint32_t get_current_core_id(void) {
    return percpu_read(cpu_id);
}


static void boot_idle_task(void){  
    apic_timer_enable();
    
    kprintf("Core: %d, TASK PID: %d\n",get_current_core_id(), get_current_task()->pid);
    // Sleeps until the next interrupt, the timer still wakes us to schedule
    while(1)
        __asm__ __volatile__("hlt");
    
    /*while(1) {
        kprintf("Core: %d, TASK PID: %d\n",get_current_core_id(), get_current_task()->pid);
        for(volatile int i = 0; i < 100000000; i++); // Simple delay
    }*/
}

static void ap_entry_point(struct limine_smp_info *cpu_info) {
    init_gdt(cpu_info->extra_argument);
    reload_idt();
   
    init_percpu_data(cpu_info->extra_argument, cpu_info->lapic_id);

    if (apic_timer_init_cpu(cpu_info->lapic_id) != 0) {
        KERROR("Failed to initialize APIC timer on CPU %u\n", cpu_info->lapic_id);
        hcf();
    }
    
    apic_timer_set_frequency(100); 
    schedule();
    while(1)
        __asm__ __volatile__("hlt");
}

// SMP initialization
void smp_init(void) {
    struct limine_smp_request *mp_request = get_smp_request();
    if (mp_request->response == NULL) {
        kprintf("MP not available, running single-core\n");
        return;
    }
    
    struct limine_smp_response *mp_response = mp_request->response;
    KSUCCESS("Found %lu CPUs\n", mp_response->cpu_count);

    apic_timer_init_cpu(mp_response->bsp_lapic_id);  
    apic_timer_set_frequency(100);

    // CPUs past MAX_CORES are never started
    total_cpus = mp_response->cpu_count < MAX_CORES ? mp_response->cpu_count : MAX_CORES;
    init_task_ctr(total_cpus);

    struct task *task1 = create_and_schedule_kernel_task(boot_idle_task);  
    struct task *task2 = create_and_schedule_kernel_task(boot_idle_task);
    struct task *task3 = create_and_schedule_kernel_task(boot_idle_task);
    struct task *task4 = create_and_schedule_kernel_task(boot_idle_task);
    create_and_schedule_kernel_task(boot_idle_task);
    KSUCCESS("Successfully created tasks for CPU IDs: %d %d %d %d\n",
            task1->cpu_id, task2->cpu_id, task3->cpu_id, task4->cpu_id);

    uint32_t next_cpu_id = 1;
    for (uint64_t i = 0; i < mp_response->cpu_count; i++) {
        struct limine_smp_info *cpu = mp_response->cpus[i];
        
        if (cpu->lapic_id == mp_response->bsp_lapic_id)
            continue; // Skip BSP, init_bsp_percpu_data already ran

        if (next_cpu_id >= MAX_CORES) {
            KERROR("Not starting CPU %lu (LAPIC ID: %u), MAX_CORES is %d\n",
                   i, cpu->lapic_id, MAX_CORES);
            continue;
        }

        kprintf("Starting CPU %lu (LAPIC ID: %u)\n", i, cpu->lapic_id);
        cpu->extra_argument = next_cpu_id++;
        // The AP starts as soon as it sees goto_address, the id must be there first
        compiler_barrier();
        cpu->goto_address = ap_entry_point;
    }

    schedule();
    for(volatile int i = 0; i < INT32_MAX; i++);
    debug_print_all_runqueues();    
}
