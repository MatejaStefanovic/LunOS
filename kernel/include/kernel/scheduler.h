#ifndef __KERNEL_SCHEDULER_H
#define __KERNEL_SCHEDULER_H

#include <kernel/tasks.h>
#include <kernel/regs.h>
#include <kernel/smp.h>

extern struct list_node all_tasks;

DECLARE_PER_CPU(struct list_node, cpu_runqueue);

void scheduler_init(void); 
void scheduler_init_cpu(void); // Init CPUs idle task

void sched_task(struct task* t, int cpu_id);
void sched_remove_task(struct task* t);

void schedule(void);
void reap_dead_task(void);

// The end of every CPU's boot code, halts until there's something to run
void idle_loop(void) __attribute__((noreturn));

struct task* get_current_task(void);
struct task *get_idle_task(int cpu_id);

extern void context_switch(struct task_context *prev, struct task_context *next);
void debug_print_all_runqueues(void);

#endif
