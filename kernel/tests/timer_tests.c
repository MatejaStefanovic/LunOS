#include <tests/timer_tests.h>
#include <kernel/timer.h>
#include <kernel/klogging.h>

static void test_timing_methods(void) {
    kprintf("=== Comprehensive Timing Test ===\n");
    
    uint64_t expected_cycles = timer_get_cycles_per_10ms();
    
    kprintf("\nTesting calibration 5 times:\n");
    
        
    uint64_t total_cycles = 0;
    uint64_t min_cycles = UINT64_MAX;
    uint64_t max_cycles = 0;
    
    for (int i = 0; i < 5; i++) {
        uint64_t start = get_cpu_cycles();
        cpu_wait_10ms();
        uint64_t end = get_cpu_cycles();
        
        uint64_t elapsed = end - start;
        total_cycles += elapsed;
        
        if (elapsed < min_cycles) min_cycles = elapsed;
        if (elapsed > max_cycles) max_cycles = elapsed;
        
        kprintf("  Test %d: %lu cycles\n", i + 1, elapsed);
    }
    
    uint64_t avg_cycles = total_cycles / 5;
    uint64_t variance = max_cycles - min_cycles;
    
    kprintf("  Average: %lu cycles\n", avg_cycles);
    kprintf("  Min: %lu, Max: %lu, Variance: %lu\n", 
            min_cycles, max_cycles, variance);
    
    // Calculate consistency percentage
    double consistency = (double)(avg_cycles - variance/2) / avg_cycles * 100.0;
    kprintf("  Consistency: %d%%\n", (int)consistency);
    
    // Additional validation: Compare CPU method against expected
    kprintf("\n=== CPU Calibration Validation ===\n");
    kprintf("Expected cycles per 10ms: %lu\n", expected_cycles);
    
    // Test CPU method accuracy
    uint64_t start = get_cpu_cycles();
    cpu_wait_10ms();
    uint64_t end = get_cpu_cycles();
    uint64_t actual = end - start;
    
    double accuracy = (double)expected_cycles / actual * 100.0;
    kprintf("Actual cycles used: %lu\n", actual);
    kprintf("Accuracy: %d%%\n", (int)accuracy);
    
    if (accuracy > 95.0 && accuracy < 105.0) {
        kprintf("CPU calibration appears accurate\n");
    } else {
        kprintf("CPU calibration may be inaccurate\n");
    }
}


void run_pit_tests(void) {
    kprintf("Starting comprehensive timing tests...\n");
    kprintf("CPU TSC frequency detection and calibration in progress...\n");
    
    test_timing_methods();
}
