#include <tests/ktest.h>
#include <kernel/klogging.h>
#include <kernel/smp.h>
#include <kernel/task_manager.h>
#include <kernel/spinlock.h>
#include <kernel/timer.h>
#include <kernel/pmm.h>
#include <kernel/scheduler.h>

#define WORKER_TIMEOUT_MS 20000

KTEST(smp_all_cpus_running, KTEST_LATE) {
    KTEST_ASSERT(total_cpus >= 1);
    for(int cpu = 0; cpu < ktest_cpu_count(); cpu++)
        KTEST_ASSERT_NE(get_percpu_data(cpu)->current_task, NULL);
}

// The load balancer must only pick CPUs that exist, a task on any other
// CPU never runs (only shows up when booted with fewer than MAX_CORES CPUs)
KTEST(tasks_only_placed_on_running_cpus, KTEST_LATE) {
    int_flags flags;
    int misplaced = 0;
    spinlock_lock_intsave(&task_list_lock, &flags);
    for(struct list_node *n = all_tasks.next; n != &all_tasks; n = n->next){
        struct task *t = container_of(n, struct task, tasks);
        if(t->cpu_id < 0 || t->cpu_id >= total_cpus)
            misplaced++;
    }
    spinlock_unlock_intrestore(&task_list_lock, flags);
    KTEST_ASSERT_EQ(misplaced, 0);
}

static void never_runs(void){
    for(;;)
        __asm__ __volatile__("hlt");
}

KTEST(schedule_on_cpu_rejects_missing_cpus, KTEST_LATE) {
    KTEST_EXPECT_ERRORS(2);
    KTEST_ASSERT_EQ(create_and_schedule_kernel_task_on_cpu(never_runs, -1), NULL);
    KTEST_ASSERT_EQ(create_and_schedule_kernel_task_on_cpu(never_runs, total_cpus), NULL);
}

// atomic_inc from every CPU at once, a missing lock prefix loses increments
#define ATOMIC_INCREMENTS 1000000
static atomic atomic_counter;
static struct ktest_workers atomic_workers;

static void atomic_inc_worker(void){
    ktest_task_start(&atomic_workers);
    for(int i = 0; i < ATOMIC_INCREMENTS; i++)
        atomic_inc(&atomic_counter);
    ktest_task_finish(&atomic_workers);
}

KTEST(smp_atomic_inc_from_every_cpu, KTEST_LATE) {
    int cpus = ktest_cpu_count();
    atomic_set(&atomic_counter, 0);
    ktest_workers_reset(&atomic_workers);

    for(int cpu = 0; cpu < cpus; cpu++)
        KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(atomic_inc_worker, cpu), NULL);
    KTEST_ASSERT(ktest_wait_for_workers(&atomic_workers, WORKER_TIMEOUT_MS));
    KTEST_ASSERT_EQ(atomic_read(&atomic_counter), cpus * ATOMIC_INCREMENTS);
}

#define LOCKED_INCREMENTS 200000
static DEFINE_SPINLOCK(test_lock);
static uint64_t locked_counter;
static struct ktest_workers locked_workers;

static void spinlock_worker(void){
    ktest_task_start(&locked_workers);
    for(int i = 0; i < LOCKED_INCREMENTS; i++){
        int_flags flags;
        spinlock_lock_intsave(&test_lock, &flags);
        locked_counter++;
        spinlock_unlock_intrestore(&test_lock, flags);
    }
    ktest_task_finish(&locked_workers);
}

KTEST(smp_spinlock_excludes_other_cpus, KTEST_LATE) {
    int cpus = ktest_cpu_count();
    locked_counter = 0;
    ktest_workers_reset(&locked_workers);

    for(int cpu = 0; cpu < cpus; cpu++)
        KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(spinlock_worker, cpu), NULL);
    KTEST_ASSERT(ktest_wait_for_workers(&locked_workers, WORKER_TIMEOUT_MS));
    KTEST_ASSERT_EQ(locked_counter, (uint64_t)cpus * LOCKED_INCREMENTS);
}

// Stack data must survive being preempted, regression test for the ISR stub
// not saving RSP (the stack was reset to its top on every resume)
#define CANARY_WORDS            512
#define REQUIRED_PREEMPTIONS    20
static struct ktest_workers canary_workers;

static uint64_t canary_value(uint64_t seed, int i){
    return seed ^ ((uint64_t)i * 0x9E3779B97F4A7C15);
}

static void stack_canary_worker(void){
    volatile uint64_t canary[CANARY_WORDS];
    ktest_task_start(&canary_workers);
    uint64_t seed = 0xC0FFEE0000000000 | get_current_core_id();
    for(int i = 0; i < CANARY_WORDS; i++)
        canary[i] = canary_value(seed, i);

    // A gap of over 1ms between two TSC reads means another task ran
    uint64_t gap = timer_get_cycles_per_10ms() / 10;
    uint64_t last = get_cpu_cycles();
    uint64_t deadline = last + gap * WORKER_TIMEOUT_MS;
    int preemptions = 0;
    while(preemptions < REQUIRED_PREEMPTIONS && last < deadline){
        uint64_t now = get_cpu_cycles();
        if(now - last > gap)
            preemptions++;
        last = now;
    }

    // Failures are KERRORs, which fail the test through the error count
    for(int i = 0; i < CANARY_WORDS; i++){
        if(canary[i] != canary_value(seed, i)){
            KERROR("CPU %u: stack canary word %d corrupted\n", get_current_core_id(), i);
            break;
        }
    }
    if(preemptions < REQUIRED_PREEMPTIONS)
        KERROR("CPU %u: only %d preemptions\n", get_current_core_id(), preemptions);
    ktest_task_finish(&canary_workers);
}

// Alone on its CPU a worker is never switched away from, so each CPU gets
// a second task that only spins
static volatile bool canary_companions_stop;

static void canary_companion(void){
    while(!canary_companions_stop)
        cpu_pause();
}

KTEST(sched_stack_survives_preemption, KTEST_LATE) {
    int cpus = ktest_cpu_count();
    ktest_workers_reset(&canary_workers);
    canary_companions_stop = false;

    for(int cpu = 0; cpu < cpus; cpu++){
        KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(canary_companion, cpu), NULL);
        KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(stack_canary_worker, cpu), NULL);
    }
    bool finished = ktest_wait_for_workers(&canary_workers, WORKER_TIMEOUT_MS + 1000);
    canary_companions_stop = true;
    KTEST_ASSERT(finished);
}

// Every CPU allocates, fills, checks and frees at once, regression test for
// kmalloc and kfree using different locks
#define STRESS_ROUNDS   2000
#define STRESS_BLOCKS   16
static struct ktest_workers stress_workers;

static uint8_t stress_byte(uint32_t tag, size_t i){
    return (uint8_t)(tag * 31 + i * 7);
}

static void kmalloc_stress_worker(void){
    ktest_task_start(&stress_workers);
    uint32_t cpu = get_current_core_id();
    uint32_t seed = 0x1234 + cpu * 7919;
    void *blocks[STRESS_BLOCKS];
    size_t sizes[STRESS_BLOCKS];
    bool failed = false;

    // Failures are KERRORs, which fail the test through the error count
    for(int round = 0; round < STRESS_ROUNDS && !failed; round++){
        for(int b = 0; b < STRESS_BLOCKS; b++){
            seed = seed * 1103515245 + 12345;
            // Mostly slab sized blocks, every 8th one comes from buddy
            sizes[b] = (b % 8 == 7) ? 16384 + (seed >> 16) % 49152
                                    : 16 + (seed >> 16) % 4096;
            blocks[b] = kmalloc(sizes[b]);
            if(!blocks[b]){
                KERROR("CPU %u: kmalloc(%lu) failed in round %d\n", cpu, sizes[b], round);
                failed = true;
                continue;
            }
            uint8_t *p = blocks[b];
            uint32_t tag = cpu * STRESS_BLOCKS + b + round;
            for(size_t i = 0; i < sizes[b]; i++)
                p[i] = stress_byte(tag, i);
        }

        // Checked only after all are allocated, so overlaps show up
        for(int b = 0; b < STRESS_BLOCKS; b++){
            if(!blocks[b])
                continue;
            uint8_t *p = blocks[b];
            uint32_t tag = cpu * STRESS_BLOCKS + b + round;
            for(size_t i = 0; i < sizes[b]; i++){
                if(p[i] != stress_byte(tag, i)){
                    KERROR("CPU %u: block %d overwritten in round %d\n", cpu, b, round);
                    failed = true;
                    break;
                }
            }
        }

        // Odd blocks first, then even, so frees interleave with neighbours
        for(int b = 1; b < STRESS_BLOCKS; b += 2)
            kfree(blocks[b]);
        for(int b = 0; b < STRESS_BLOCKS; b += 2)
            kfree(blocks[b]);
    }

    ktest_task_finish(&stress_workers);
}

KTEST(kmalloc_stress_every_cpu_at_once, KTEST_LATE) {
    int cpus = ktest_cpu_count();
    ktest_workers_reset(&stress_workers);

    for(int cpu = 0; cpu < cpus; cpu++)
        KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(kmalloc_stress_worker, cpu), NULL);
    KTEST_ASSERT(ktest_wait_for_workers(&stress_workers, WORKER_TIMEOUT_MS));
}
