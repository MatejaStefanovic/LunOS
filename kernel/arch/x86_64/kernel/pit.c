#include <kernel/pit.h>
#include <kernel/timer.h>
#include <kernel/io.h>

#define PIT_CHANNEL2_DATA   0x42
#define PIT_COMMAND         0x43
// Channel 2, low then high byte, mode 0 (OUT goes high when the count hits 0)
#define PIT_CHANNEL2_MODE0  0xB0

// Port 0x61 controls channel 2: bit 0 is its gate, bit 1 the speaker,
// bit 5 reads back channel 2's OUT pin
#define PIT_CONTROL_PORT    0x61
#define PIT_CHANNEL2_GATE   0x01
#define PIT_SPEAKER_ENABLE  0x02
#define PIT_CHANNEL2_OUT    0x20

// Upper bound on how long to poll, as TSC cycles per ms of a 10 GHz CPU,
// the TSC isn't calibrated yet when this runs
#define PIT_TIMEOUT_CYCLES_PER_MS 10000000ULL

static uint32_t countdown_ms;

int pit_start_countdown(uint32_t ms){
    if(ms == 0 || ms > PIT_MAX_WAIT_MS)
        return -1;
    uint16_t count = (uint16_t)(PIT_FREQUENCY_HZ * ms / 1000);
    countdown_ms = ms;

    // Gate on so channel 2 counts, speaker off so nothing beeps
    uint8_t control = inb(PIT_CONTROL_PORT);
    outb(PIT_CONTROL_PORT, (control & ~PIT_SPEAKER_ENABLE) | PIT_CHANNEL2_GATE);

    // Counting starts once the high byte is written
    outb(PIT_COMMAND, PIT_CHANNEL2_MODE0);
    outb(PIT_CHANNEL2_DATA, count & 0xFF);
    outb(PIT_CHANNEL2_DATA, count >> 8);
    return 0;
}

int pit_wait_countdown(void){
    uint64_t deadline = get_cpu_cycles() + countdown_ms * PIT_TIMEOUT_CYCLES_PER_MS;
    while(!(inb(PIT_CONTROL_PORT) & PIT_CHANNEL2_OUT)){
        if(get_cpu_cycles() > deadline)
            return -1;
    }
    return 0;
}
