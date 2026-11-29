#include <tests/ktest.h>
#include <kernel/klogging.h>
#include <kernel/io.h>
#include <kernel/halt.h>
#include <kernel/smp.h>
#include <kernel/task_manager.h>
#include <kernel/apic.h>
#include <kernel/timer.h>

#define QEMU_DEBUG_EXIT_PORT    0xF4
#define CPU_STARTUP_TIMEOUT_MS  5000

extern const struct ktest *const __ktests_start[];
extern const struct ktest *const __ktests_end[];

static const struct ktest *current_test;
static bool current_failed;
static int current_expected_errors;
static int total_passed;
static int total_failed;

void ktest_fail(const char *file, int line, const char *expr){
    current_failed = true;
    KERROR("%s:%d: assertion failed: %s\n", file, line, expr);
}

void ktest_fail_values(const char *file, int line, const char *expr,
                       uint64_t left, uint64_t right){
    current_failed = true;
    KERROR("%s:%d: assertion failed: %s (left 0x%lx, right 0x%lx)\n",
           file, line, expr, left, right);
}

void ktest_expect_errors(int count){
    current_expected_errors = count;
}

const char *ktest_current_name(void){
    return current_test ? current_test->name : "none";
}

bool ktest_current_failed(void){
    return current_failed;
}

int ktest_run_phase(enum ktest_phase phase){
    int failed = 0;

    for(const struct ktest *const *t = __ktests_start; t < __ktests_end; t++){
        if((*t)->phase != phase)
            continue;

        current_test = *t;
        current_failed = false;
        current_expected_errors = 0;
        int errors_before = kerror_count();

        (*t)->func();

        // Checked only if no assert failed, a failed assert already explains it
        int errors = kerror_count() - errors_before;
        if(!current_failed && errors != current_expected_errors){
            current_failed = true;
            KERROR("%s caused %d error(s), expected %d\n",
                   (*t)->name, errors, current_expected_errors);
        }

        current_test = NULL;

        if(current_failed){
            KTESTFAIL("%s (%s)\n", (*t)->name, (*t)->file);
            failed++;
            total_failed++;
        } else {
            KTESTPASS("%s\n", (*t)->name);
            total_passed++;
        }
    }

    return failed;
}

int ktest_report(void){
    kprintf("=== %d passed, %d failed ===\n", total_passed, total_failed);
    return total_failed;
}

void ktest_exit(int failures){
    outb(QEMU_DEBUG_EXIT_PORT, failures ? 1 : 0);
    hcf();
}

int ktest_cpu_count(void){
    return total_cpus < MAX_CORES ? total_cpus : MAX_CORES;
}

static uint64_t ms_to_cycles(uint64_t ms){
    return ms * (timer_get_cycles_per_10ms() / 10);
}

void ktest_workers_reset(struct ktest_workers *workers){
    for(int cpu = 0; cpu < MAX_CORES; cpu++){
        workers->started[cpu] = false;
        workers->done[cpu] = false;
    }
}

bool ktest_wait_for_workers(struct ktest_workers *workers, uint64_t timeout_ms){
    uint64_t deadline = get_cpu_cycles() + ms_to_cycles(timeout_ms);
    bool all_done = true;

    for(int cpu = 0; cpu < ktest_cpu_count(); cpu++){
        while(!workers->done[cpu] && get_cpu_cycles() < deadline)
            cpu_pause();
        if(!workers->done[cpu]){
            KERROR("Worker on CPU %d didn't finish within %lu ms\n", cpu, timeout_ms);
            all_done = false;
        }
    }
    return all_done;
}

// Holds every worker until all have started
void ktest_task_start(struct ktest_workers *workers){
    workers->started[get_current_core_id()] = true;
    for(int cpu = 0; cpu < ktest_cpu_count(); cpu++)
        while(!workers->started[cpu])
            cpu_pause();
}

// Parks the worker forever
void ktest_task_finish(struct ktest_workers *workers){
    struct task *self = get_current_task();
    if(self->cpu_id != (int)get_current_core_id())
        KERROR("Task scheduled on CPU %d ran on CPU %u\n", self->cpu_id, get_current_core_id());

    // Results must be stored before the runner can see done
    compiler_barrier();
    workers->done[get_current_core_id()] = true;
    for(;;)
        __asm__ __volatile__("hlt");
}

static void wait_for_all_cpus(void){
    uint64_t deadline = get_cpu_cycles() + ms_to_cycles(CPU_STARTUP_TIMEOUT_MS);
    for(int cpu = 0; cpu < ktest_cpu_count(); cpu++){
        while(!get_percpu_data(cpu)->current_task && get_cpu_cycles() < deadline)
            cpu_pause();
    }
}

void ktest_late_task(void){
    // This task may be the first one to run so enable
    // APIC timer for BSP
    apic_timer_enable();
    wait_for_all_cpus();

    ktest_run_phase(KTEST_LATE);
    // No more preemption because a broken scheduler 
    // must not keep us from exiting
    save_and_disable_interrupts();
    int failures = ktest_report();
    KSUCCESS("SELFTEST finished\n");
    ktest_exit(failures);
}
