#include <tests/ktest.h>
#include <kernel/klogging.h>
#include <kernel/io.h>
#include <kernel/halt.h>

#define QEMU_DEBUG_EXIT_PORT    0xF4

extern const struct ktest *const __ktests_start[];
extern const struct ktest *const __ktests_end[];

static bool current_failed;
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

bool ktest_current_failed(void){
    return current_failed;
}

int ktest_run_phase(enum ktest_phase phase){
    int failed = 0;

    for(const struct ktest *const *t = __ktests_start; t < __ktests_end; t++){
        if((*t)->phase != phase)
            continue;

        current_failed = false;
        (*t)->func();

        if(current_failed){
            kprintf("[FAIL] %s (%s)\n", (*t)->name, (*t)->file);
            failed++;
            total_failed++;
        } else {
            kprintf("[PASS] %s\n", (*t)->name);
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
