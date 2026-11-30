#include <tests/ktest.h>
#include <kernel/timer.h>
#include <kernel/klogging.h>
#include <kernel/apic.h>
#include <kernel/atomic.h>
#include <kernel/io.h>
#include <kernel/smp.h>
#include <kernel/task_manager.h>
#include <kernel/spinlock.h>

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

// One RTC second measured with the TSC, an independent check of whichever
// method calibrated the TSC
#define CMOS_ADDRESS            0x70
#define CMOS_DATA               0x71
#define RTC_SECONDS             0x00
#define RTC_REGISTER_A          0x0A
#define RTC_UPDATE_IN_PROGRESS  0x80

static uint8_t rtc_read(uint8_t reg){
    outb(CMOS_ADDRESS, reg);
    return inb(CMOS_DATA);
}

static uint8_t rtc_wait_for_next_second(void){
    while(rtc_read(RTC_REGISTER_A) & RTC_UPDATE_IN_PROGRESS)
        ;
    uint8_t second = rtc_read(RTC_SECONDS);
    while(rtc_read(RTC_SECONDS) == second)
        ;
    return rtc_read(RTC_SECONDS);
}

KTEST(timer_tsc_calibration_matches_rtc, KTEST_EARLY) {
    rtc_wait_for_next_second();
    uint64_t start = get_cpu_cycles();
    rtc_wait_for_next_second();
    uint64_t measured = get_cpu_cycles() - start;

    uint64_t calibrated = timer_get_cycles_per_10ms() * 100;
    kprintf("TSC: calibrated %lu, RTC measured %lu cycles per second\n", calibrated, measured);
    KTEST_ASSERT(calibrated > measured - measured / 100);
    KTEST_ASSERT(calibrated < measured + measured / 100);
}

// The scheduler runs the LAPIC timer at 100 Hz, so every CPU should tick once
// per 10 ms, a wrong LAPIC calibration is off by a lot more than 30%
#define TICK_WINDOW_MS      200
#define WORKER_TIMEOUT_MS   5000
static struct ktest_workers tick_workers;

// Read together with interrupts off so no tick lands between the two reads
static void read_ticks_and_cycles(uint64_t *ticks, uint64_t *cycles){
    int_flags flags = save_and_disable_interrupts();
    *ticks = apic_timer_get_ticks();
    *cycles = get_cpu_cycles();
    restore_interrupts(flags);
}

static void tick_rate_worker(void){
    ktest_task_start(&tick_workers);
    uint64_t cycles_per_10ms = timer_get_cycles_per_10ms();
    uint64_t start_ticks, start_cycles, end_ticks, end_cycles;

    read_ticks_and_cycles(&start_ticks, &start_cycles);
    while(get_cpu_cycles() - start_cycles < TICK_WINDOW_MS / 10 * cycles_per_10ms)
        cpu_pause();
    read_ticks_and_cycles(&end_ticks, &end_cycles);

    // Other tasks share the CPU, so more than TICK_WINDOW_MS may have passed
    uint64_t ticks = end_ticks - start_ticks;
    uint64_t expected = (end_cycles - start_cycles) / cycles_per_10ms;

    // Failures are KERRORs, which fail the test through the error count
    if(ticks < expected * 7 / 10 || ticks > expected * 13 / 10 + 1)
        KERROR("CPU %u: %lu timer ticks in %lu ms, expected about %lu\n",
               get_current_core_id(), ticks, expected * 10, expected);
    ktest_task_finish(&tick_workers);
}

KTEST(timer_ticks_at_100hz_on_every_cpu, KTEST_LATE) {
    int cpus = ktest_cpu_count();
    ktest_workers_reset(&tick_workers);

    for(int cpu = 0; cpu < cpus; cpu++)
        KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(tick_rate_worker, cpu), NULL);
    KTEST_ASSERT(ktest_wait_for_workers(&tick_workers, WORKER_TIMEOUT_MS));
}
