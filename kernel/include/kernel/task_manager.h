#ifndef __KERNEL_TASK_MANAGER_H
#define __KERNEL_TASK_MANAGER_H

#include <kernel/scheduler.h>
#include <kernel/tasks.h>
#include <kernel/apic.h>


struct task* create_and_schedule_kernel_task(void (*func)(void));
struct task* create_and_schedule_kernel_task_on_cpu(void (*func)(void), int cpu_id);
void init_task_ctr(int cpu_count);
void task_exit(int exit_code) __attribute__((noreturn));
void wake_up_task(struct task* task);

#endif
