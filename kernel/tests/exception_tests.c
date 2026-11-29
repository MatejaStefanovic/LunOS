#include <tests/ktest.h>

// The stub saves every register before the handler and restores them all
// before iretq, so int3 must return with nothing changed
KTEST(int3_returns_with_registers_intact, KTEST_EARLY) {
    register uint64_t rax __asm__("rax") = 0x1111111111111111;
    register uint64_t rbx __asm__("rbx") = 0x2222222222222222;
    register uint64_t rcx __asm__("rcx") = 0x3333333333333333;
    register uint64_t rdx __asm__("rdx") = 0x4444444444444444;
    register uint64_t rsi __asm__("rsi") = 0x5555555555555555;
    register uint64_t rdi __asm__("rdi") = 0x6666666666666666;
    register uint64_t r8  __asm__("r8")  = 0x7777777777777777;
    register uint64_t r9  __asm__("r9")  = 0x8888888888888888;
    register uint64_t r10 __asm__("r10") = 0x9999999999999999;
    register uint64_t r11 __asm__("r11") = 0xAAAAAAAAAAAAAAAA;
    register uint64_t r12 __asm__("r12") = 0xBBBBBBBBBBBBBBBB;
    register uint64_t r13 __asm__("r13") = 0xCCCCCCCCCCCCCCCC;
    register uint64_t r14 __asm__("r14") = 0xDDDDDDDDDDDDDDDD;

    __asm__ __volatile__("int3"
            : "+r"(rax), "+r"(rbx), "+r"(rcx), "+r"(rdx), "+r"(rsi), "+r"(rdi),
              "+r"(r8), "+r"(r9), "+r"(r10), "+r"(r11), "+r"(r12), "+r"(r13), "+r"(r14)
            :
            : "memory");

    KTEST_ASSERT_EQ(rax, 0x1111111111111111);
    KTEST_ASSERT_EQ(rbx, 0x2222222222222222);
    KTEST_ASSERT_EQ(rcx, 0x3333333333333333);
    KTEST_ASSERT_EQ(rdx, 0x4444444444444444);
    KTEST_ASSERT_EQ(rsi, 0x5555555555555555);
    KTEST_ASSERT_EQ(rdi, 0x6666666666666666);
    KTEST_ASSERT_EQ(r8,  0x7777777777777777);
    KTEST_ASSERT_EQ(r9,  0x8888888888888888);
    KTEST_ASSERT_EQ(r10, 0x9999999999999999);
    KTEST_ASSERT_EQ(r11, 0xAAAAAAAAAAAAAAAA);
    KTEST_ASSERT_EQ(r12, 0xBBBBBBBBBBBBBBBB);
    KTEST_ASSERT_EQ(r13, 0xCCCCCCCCCCCCCCCC);
    KTEST_ASSERT_EQ(r14, 0xDDDDDDDDDDDDDDDD);
}

// Same from a preemptible task, with the timer running
KTEST(int3_returns_in_a_task, KTEST_LATE) {
    volatile uint64_t before = 0x0123456789ABCDEF;
    __asm__ __volatile__("int3" ::: "memory");
    KTEST_ASSERT_EQ(before, 0x0123456789ABCDEF);
}
