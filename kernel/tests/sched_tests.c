#include <tests/ktest.h>
#include <kernel/klogging.h>
#include <kernel/task_manager.h>
#include <kernel/timer.h>
#include <kernel/scheduler.h>
#include <kernel/atomic.h>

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
    for(;;)
        __asm__ __volatile__("hlt");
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
#define YIELDS              100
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
    for(;;)
        __asm__ __volatile__("hlt");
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
        while(!yield_finished[i] && get_cpu_cycles() < deadline)
            cpu_pause();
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
