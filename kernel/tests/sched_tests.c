#include <tests/ktest.h>
#include <kernel/klogging.h>
#include <kernel/task_manager.h>
#include <kernel/timer.h>
#include <kernel/scheduler.h>
#include <kernel/atomic.h>
#include <kernel/spinlock.h>
#include <kernel/smp.h>
#include <kernel/gdt_init.h>

// Three tasks share one CPU, each measures its own slices over the same
// window, round robin at 100 Hz should give each ~10ms slices and equal time
#define SLICE_WORKERS       3
#define START_DELAY_MS      200
#define MEASURE_MS          1000
#define MIN_SLICE_MS        5
#define MAX_SLICE_MS        20

static volatile uint64_t window_start;
static volatile uint64_t window_end;
static volatile uint64_t run_cycles[SLICE_WORKERS];
static volatile int slice_count[SLICE_WORKERS];
static volatile bool slice_done[SLICE_WORKERS];

static void measure_slices(int index){
    // Other tasks run full 10ms slices, shorter gaps are the host pausing
    // the vCPU (or interrupts), they count as part of our slice
    uint64_t switch_gap = 5 * (timer_get_cycles_per_10ms() / 10);
    while(get_cpu_cycles() < window_start)
        cpu_pause();

    uint64_t last = get_cpu_cycles();
    uint64_t slice_start = 0;   // 0 while in the first, partial slice
    uint64_t total = 0;
    int slices = 0;
    while(last < window_end){
        uint64_t now = get_cpu_cycles();
        if(now - last > switch_gap){
            if(slice_start){
                total += last - slice_start;
                slices++;
            }
            slice_start = now;
        }
        last = now;
    }

    // Only complete slices are counted, the one cut off by window_end isn't
    run_cycles[index] = total;
    slice_count[index] = slices;
    compiler_barrier();
    slice_done[index] = true;
}

static void slice_worker_0(void){ measure_slices(0); }
static void slice_worker_1(void){ measure_slices(1); }
static void slice_worker_2(void){ measure_slices(2); }

KTEST(sched_round_robin_gives_equal_10ms_slices, KTEST_LATE) {
    void (*workers[SLICE_WORKERS])(void) = { slice_worker_0, slice_worker_1, slice_worker_2 };
    int cpu = ktest_cpu_count() - 1;
    uint64_t cycles_per_ms = timer_get_cycles_per_10ms() / 10;

    for(int i = 0; i < SLICE_WORKERS; i++)
        slice_done[i] = false;
    window_start = get_cpu_cycles() + START_DELAY_MS * cycles_per_ms;
    window_end = window_start + MEASURE_MS * cycles_per_ms;

    for(int i = 0; i < SLICE_WORKERS; i++)
        KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(workers[i], cpu), NULL);

    uint64_t deadline = window_end + 2000 * cycles_per_ms;
    for(int i = 0; i < SLICE_WORKERS; i++){
        while(!slice_done[i] && get_cpu_cycles() < deadline)
            cpu_pause();
        KTEST_ASSERT(slice_done[i]);
    }

    uint64_t min_run = UINT64_MAX, max_run = 0;
    for(int i = 0; i < SLICE_WORKERS; i++){
        KTEST_ASSERT(slice_count[i] > 0);
        uint64_t average_slice = run_cycles[i] / slice_count[i];
        kprintf("CPU %d task %d: %d slices, %lu ms run, %lu us average slice\n",
                cpu, i, slice_count[i], run_cycles[i] / cycles_per_ms,
                average_slice * 1000 / cycles_per_ms);

        KTEST_ASSERT(average_slice >= MIN_SLICE_MS * cycles_per_ms);
        KTEST_ASSERT(average_slice <= MAX_SLICE_MS * cycles_per_ms);
        if(run_cycles[i] < min_run) min_run = run_cycles[i];
        if(run_cycles[i] > max_run) max_run = run_cycles[i];
    }
    // Round robin, so the run times may differ by about one slice
    KTEST_ASSERT(min_run * 4 >= max_run * 3);
}

// Two tasks on one CPU call schedule() themselves, each call must come back
// right after itself with the task's values intact and the other task having
// run in between, a task used to resume at its last timer interrupt instead
#define YIELD_WORKERS       2
#define YIELDS              5000
#define YIELD_TIMEOUT_MS    20000

static volatile uint64_t yields_done[YIELD_WORKERS];
static volatile int yields_with_switch[YIELD_WORKERS];
static volatile bool yield_finished[YIELD_WORKERS];

static void yield_loop(int index){
    int other = 1 - index;
    uint64_t seed = 0x5EED000000000000 | (uint64_t)index << 32;

    for(uint64_t i = 0; i < YIELDS; i++){
        uint64_t v0 = seed ^ i, v1 = v0 * 3, v2 = v1 + 7;
        uint64_t v3 = v2 ^ 0xABCD, v4 = v3 << 1, v5 = v4 - i;
        // Hides the values from the compiler, so it has to keep them across
        // the call (in callee-saved registers or on the stack) instead of
        // computing them again afterwards
        __asm__ __volatile__("" : "+r"(v0), "+r"(v1), "+r"(v2), "+r"(v3), "+r"(v4), "+r"(v5));
        uint64_t other_before = yields_done[other];

        schedule();

        if(v0 != (seed ^ i) || v1 != v0 * 3 || v2 != v1 + 7 ||
           v3 != (v2 ^ 0xABCD) || v4 != v3 << 1 || v5 != v4 - i){
            KERROR("Yield worker %d: values changed by schedule() in round %lu\n", index, i);
            break;
        }
        if(yields_done[other] != other_before)
            yields_with_switch[index]++;
        yields_done[index] = i + 1;
    }

    compiler_barrier();
    yield_finished[index] = true;
}

static void yield_worker_0(void){ yield_loop(0); }
static void yield_worker_1(void){ yield_loop(1); }

KTEST(sched_schedule_returns_to_its_caller, KTEST_LATE) {
    void (*workers[YIELD_WORKERS])(void) = { yield_worker_0, yield_worker_1 };
    int cpu = ktest_cpu_count() - 1;
    uint64_t deadline = get_cpu_cycles() + YIELD_TIMEOUT_MS * (timer_get_cycles_per_10ms() / 10);

    for(int i = 0; i < YIELD_WORKERS; i++){
        yields_done[i] = 0;
        yields_with_switch[i] = 0;
        yield_finished[i] = false;
    }
    for(int i = 0; i < YIELD_WORKERS; i++)
        KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(workers[i], cpu), NULL);

    for(int i = 0; i < YIELD_WORKERS; i++){
        // With 1 CPU the workers share CPU 0 with us, so hand it over
        // instead of spinning through our whole time slice
        while(!yield_finished[i] && get_cpu_cycles() < deadline)
            schedule();
        KTEST_ASSERT(yield_finished[i]);
    }
    kprintf("Yields that ran the other task first: %d and %d of %d\n",
            yields_with_switch[0], yields_with_switch[1], YIELDS);
    for(int i = 0; i < YIELD_WORKERS; i++){
        KTEST_ASSERT_EQ(yields_done[i], YIELDS);
        // Both are on the same runqueue, so most yields go through the other
        KTEST_ASSERT(yields_with_switch[i] > YIELDS / 2);
    }
}

// Whether t is still in the global task list, task_destroy takes it out
static bool task_in_list(struct task *t){
    bool found = false;
    int_flags flags;
    spinlock_lock_intsave(&task_list_lock, &flags);
    for(struct list_node *n = all_tasks.next; n != &all_tasks; n = n->next){
        if(container_of(n, struct task, tasks) == t){
            found = true;
            break;
        }
    }
    spinlock_unlock_intrestore(&task_list_lock, flags);
    return found;
}

static int task_list_length(void){
    int length = 0;
    int_flags flags;
    spinlock_lock_intsave(&task_list_lock, &flags);
    for(struct list_node *n = all_tasks.next; n != &all_tasks; n = n->next)
        length++;
    spinlock_unlock_intrestore(&task_list_lock, flags);
    return length;
}

// Waits until t is freed, false on timeout
static bool wait_until_freed(struct task *t, uint64_t timeout_ms){
    uint64_t deadline = get_cpu_cycles() + timeout_ms * (timer_get_cycles_per_10ms() / 10);
    while(task_in_list(t)){
        if(get_cpu_cycles() > deadline)
            return false;
        cpu_pause();
    }
    return true;
}

#define EXIT_TIMEOUT_MS 2000

// A task that called task_exit used to be picked again by schedule()
static volatile int ran_after_exit;
// Through a volatile pointer so the compiler can't use noreturn to drop
// the code after the call, that code must simply never run
static void (*volatile exit_through_pointer)(int) = task_exit;

static void exiting_worker(void){
    exit_through_pointer(0);
    ran_after_exit++;
}

KTEST(sched_task_exit_never_returns, KTEST_LATE) {
    ran_after_exit = 0;
    struct task *t = create_and_schedule_kernel_task_on_cpu(exiting_worker, ktest_cpu_count() - 1);
    KTEST_ASSERT_NE(t, NULL);
    KTEST_ASSERT(wait_until_freed(t, EXIT_TIMEOUT_MS));

    // Some more ticks in which a dead task could wrongly run again
    uint64_t settle = get_cpu_cycles() + 10 * timer_get_cycles_per_10ms();
    while(get_cpu_cycles() < settle)
        cpu_pause();
    KTEST_ASSERT_EQ(ran_after_exit, 0);
}

// Returning from the task's function ends the task through the trampoline,
// many in a row checks every one of them gets freed
#define RETURNING_TASKS 200

static void returning_worker(void){
}

KTEST(sched_returning_task_is_freed, KTEST_LATE) {
    int cpus = ktest_cpu_count();
    int tasks_before = task_list_length();

    for(int i = 0; i < RETURNING_TASKS; i++){
        struct task *t = create_and_schedule_kernel_task_on_cpu(returning_worker, i % cpus);
        KTEST_ASSERT_NE(t, NULL);
        KTEST_ASSERT(wait_until_freed(t, EXIT_TIMEOUT_MS));
    }
    KTEST_ASSERT_EQ(task_list_length(), tasks_before);
}

// Once its tasks are gone a CPU must fall back to its idle task. CPU 0 runs
// this test itself, so only the other CPUs are checked
KTEST(sched_cpu_runs_idle_task_when_empty, KTEST_LATE) {
    int cpus = ktest_cpu_count();
    for(int cpu = 1; cpu < cpus; cpu++){
        struct task *t = create_and_schedule_kernel_task_on_cpu(returning_worker, cpu);
        KTEST_ASSERT_NE(t, NULL);
        KTEST_ASSERT(wait_until_freed(t, EXIT_TIMEOUT_MS));
    }

    for(int cpu = 1; cpu < cpus; cpu++)
        KTEST_ASSERT_EQ(get_percpu_data(cpu)->current_task, get_idle_task(cpu));
}

// Each switch points the CPU's rsp0 at the top of the next task's stack,
// where its interrupt frames will go once tasks run in user mode
#define RSP0_TIMEOUT_MS 5000
static struct ktest_workers rsp0_workers;

static void rsp0_check_worker(void){
    ktest_task_start(&rsp0_workers);
    struct task *self = get_current_task();
    uint64_t stack_top = (uint64_t)self->kernel_stack_base + KERNEL_STACK_SIZE;

    // Failures are KERRORs, which fail the test through the error count
    if(percpu_read(tss)->rsp0 != stack_top)
        KERROR("CPU %u: rsp0 0x%lx, task's stack top 0x%lx\n",
               get_current_core_id(), percpu_read(tss)->rsp0, stack_top);
    ktest_task_finish(&rsp0_workers);
}

KTEST(sched_rsp0_is_running_task_stack_top, KTEST_LATE) {
    int cpus = ktest_cpu_count();
    ktest_workers_reset(&rsp0_workers);

    for(int cpu = 0; cpu < cpus; cpu++)
        KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(rsp0_check_worker, cpu), NULL);
    KTEST_ASSERT(ktest_wait_for_workers(&rsp0_workers, RSP0_TIMEOUT_MS));
}
