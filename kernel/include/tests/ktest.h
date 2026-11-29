#ifndef __TEST_KTEST_H
#define __TEST_KTEST_H

#include <stdint.h>
#include <stdbool.h>

 
enum ktest_phase {
    KTEST_EARLY,    // memory managers are up (buddy, slab, vmm)
    KTEST_LATE,     // SMP and the scheduler are running
};

struct ktest {
    const char *name;
    const char *file;
    enum ktest_phase phase;
    void (*func)(void);
};

// Defines a test and registers it in the .ktests section, the runner finds
// every test there so nothing has to be added to a list by hand
#define KTEST(test_name, test_phase)                                        \
    static void ktest_func_##test_name(void);                               \
    static const struct ktest ktest_desc_##test_name = {                    \
        .name = #test_name,                                                 \
        .file = __FILE__,                                                   \
        .phase = test_phase,                                                \
        .func = ktest_func_##test_name,                                     \
    };                                                                      \
    __attribute__((used, section(".ktests")))                               \
    static const struct ktest *const ktest_ptr_##test_name =                \
        &ktest_desc_##test_name;                                            \
    static void ktest_func_##test_name(void)

void ktest_fail(const char *file, int line, const char *expr);
void ktest_expect_errors(int count);
void ktest_fail_values(const char *file, int line, const char *expr,
                       uint64_t left, uint64_t right);
bool ktest_current_failed(void);

// A failed assert marks the test as failed and returns from the test
// function, so asserts only end the test when used in the KTEST body itself
#define KTEST_ASSERT(cond)                                                  \
    do {                                                                    \
        if (!(cond)) {                                                      \
            ktest_fail(__FILE__, __LINE__, #cond);                          \
            return;                                                         \
        }                                                                   \
    } while (0)

#define KTEST_ASSERT_EQ(a, b)                                               \
    do {                                                                    \
        uint64_t ktest_left = (uint64_t)(a);                                \
        uint64_t ktest_right = (uint64_t)(b);                               \
        if (ktest_left != ktest_right) {                                    \
            ktest_fail_values(__FILE__, __LINE__, #a " == " #b,             \
                              ktest_left, ktest_right);                     \
            return;                                                         \
        }                                                                   \
    } while (0)

#define KTEST_ASSERT_NE(a, b)                                               \
    do {                                                                    \
        uint64_t ktest_left = (uint64_t)(a);                                \
        uint64_t ktest_right = (uint64_t)(b);                               \
        if (ktest_left == ktest_right) {                                    \
            ktest_fail_values(__FILE__, __LINE__, #a " != " #b,             \
                              ktest_left, ktest_right);                     \
            return;                                                         \
        }                                                                   \
    } while (0)

// For tests that trigger errors on purpose
#define KTEST_EXPECT_ERRORS(count) ktest_expect_errors(count)

// Runs every registered test of one phase
int ktest_run_phase(enum ktest_phase phase);

// Prints the totals of all phases run so far
int ktest_report(void);

void ktest_exit(int failures);

#endif
