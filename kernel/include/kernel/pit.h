#ifndef __KERNEL_PIT_H
#define __KERNEL_PIT_H

#include <stdint.h>

// 8254 Programmable Interval Timer, its input clock is the same on every PC
#define PIT_FREQUENCY_HZ    1193182
// Longest countdown one 16 bit count allows (65535 / 1193182 Hz)
#define PIT_MAX_WAIT_MS     54

// One shot countdown on PIT channel 2, polled, interrupts aren't used
// Split in two so a caller can read its own clock right after the start
// Returns -1 if ms is out of range
int pit_start_countdown(uint32_t ms);
// Returns -1 if the countdown never ended (no PIT)
int pit_wait_countdown(void);

#endif
