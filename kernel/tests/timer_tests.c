#include <tests/ktest.h>
#include <kernel/timer.h>
#include <kernel/klogging.h>

// Same sane range calibrate_cpu_timing accepts (100 MHz to 10 GHz)
#define MIN_CYCLES_PER_10MS 1000000UL
#define MAX_CYCLES_PER_10MS 100000000UL

KTEST(timer_calibration_in_sane_range, KTEST_EARLY) {
    uint64_t expected = timer_get_cycles_per_10ms();
    kprintf("TSC: %lu cycles per 10ms (%lu MHz)\n", expected, expected / 10000);
    KTEST_ASSERT(expected >= MIN_CYCLES_PER_10MS);
    KTEST_ASSERT(expected <= MAX_CYCLES_PER_10MS);
}

// TSC measured against TSC, so this only checks the wait loop itself
KTEST(timer_cpu_wait_10ms_waits_long_enough, KTEST_EARLY) {
    uint64_t expected = timer_get_cycles_per_10ms();
    uint64_t min_cycles = UINT64_MAX, max_cycles = 0;

    for(int i = 0; i < 5; i++){
        uint64_t start = get_cpu_cycles();
        cpu_wait_10ms();
        uint64_t elapsed = get_cpu_cycles() - start;

        if(elapsed < min_cycles) min_cycles = elapsed;
        if(elapsed > max_cycles) max_cycles = elapsed;
    }
    kprintf("cpu_wait_10ms: min %lu, max %lu cycles\n", min_cycles, max_cycles);

    KTEST_ASSERT(min_cycles >= expected);
    KTEST_ASSERT(max_cycles < expected * 2);
}
