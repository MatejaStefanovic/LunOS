#ifndef __KERNEL_SMP_H
#define __KERNEL_SMP_H

#include <kernel/limine_requests.h>
#include <stddef.h>

extern int total_cpus;

#define MAX_CORES 16 

struct task;
struct task_state_seg;

// What each CPU knows about itself
// The GS of a CPU base points at its own copy
struct percpu_data {
    struct percpu_data *self;   // must be first, this_cpu() reads %gs:0
    uint32_t cpu_id;
    uint32_t lapic_id;
    struct task *current_task;
    struct task_state_seg *tss;
};

#define percpu_read(field) ({                                               \
    __typeof__(((struct percpu_data *)0)->field) percpu_value;              \
    __asm__ __volatile__("mov %%gs:%c1, %0" : "=r"(percpu_value)            \
                         : "i"(offsetof(struct percpu_data, field)));       \
    percpu_value; })

#define percpu_write(field, value) ({                                       \
    __typeof__(((struct percpu_data *)0)->field) percpu_value = (value);    \
    __asm__ __volatile__("mov %0, %%gs:%c1" : : "r"(percpu_value),          \
                         "i"(offsetof(struct percpu_data, field)) : "memory"); })

static inline struct percpu_data *this_cpu(void){
    return percpu_read(self);
}

struct percpu_data *get_percpu_data(int cpu_id);

#define DECLARE_PER_CPU(type, name) \
    extern type __percpu_##name[MAX_CORES]

#define DEFINE_PER_CPU(type, name) \
    static type __percpu_##name[MAX_CORES]

#define DEFINE_PER_CPU_GLOBAL(type, name) \
    type __percpu_##name[MAX_CORES]

#define DEFINE_PER_CPU_VOLATILE(type, name) \
    static volatile type __percpu_##name[MAX_CORES]

#define this_core_read(var) \
    (__percpu_##var[get_current_core_id()])

#define this_core_write(var, value) \
    (__percpu_##var[get_current_core_id()] = (value))

void init_bsp_percpu_data(void);
void smp_init(void);
uint32_t get_current_core_id(void);

#endif
