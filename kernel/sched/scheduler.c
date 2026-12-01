#include <kernel/scheduler.h>
#include <kernel/smp.h>
#include <kernel/spinlock.h>
#include <kernel/klogging.h>
#include <kernel/gdt_init.h>

struct list_node all_tasks; 

DEFINE_PER_CPU_GLOBAL(struct list_node, cpu_runqueue);
DEFINE_PER_CPU(spinlock, runqueue_lock);

// Runs when a CPU has nothing else to do, never on a runqueue
DEFINE_PER_CPU(struct task, idle_task);

// A task that exited can't free the stack it's running on, the next task
// to run on this CPU frees it by calling reap_dead_task()
DEFINE_PER_CPU(struct task*, dead_task);

void scheduler_init(void){
    list_init(&all_tasks);
    
    for(int i = 0; i < MAX_CORES; i++){
        list_init(&__percpu_cpu_runqueue[i]);
        __percpu_runqueue_lock[i] = (spinlock)SPINLOCK_INIT;
    }
    
    scheduler_init_cpu();
}

void scheduler_init_cpu(void){
    uint32_t cpu_id = get_current_core_id();
    struct task *idle = &__percpu_idle_task[cpu_id];

    idle->pid = 0;
    idle->cpu_id = cpu_id;
    idle->state = TASK_RUNNING;
    idle->kernel_stack_base = NULL;     // runs on the stack the bootloader gave to this CPU
    list_init(&idle->tasks_runnable);
    percpu_write(current_task, idle);
}

struct task *get_idle_task(int cpu_id){
    return &__percpu_idle_task[cpu_id];
}

void idle_loop(void){
    for(;;){
        __asm__ __volatile__("sti; hlt");
    }
}

void sched_task(struct task* task, int cpu_id) { 
    if (!task)
        return;
    
    // Add to current CPU's runqueue using tasks_runnable node
    // note: it isn't necessary to disable interrupts but it will 
    // prove useful later when I switch to a priority scheduler or 
    // if we switch to a task that calls sched_task immediately
    // (makes it not waste a lot of cycles before the task that locked
    // releases the lock
    int_flags flags;
    spinlock_lock_intsave(&__percpu_runqueue_lock[cpu_id], &flags);
    list_add_tail(&task->tasks_runnable, &__percpu_cpu_runqueue[cpu_id]);
    spinlock_unlock_intrestore(&__percpu_runqueue_lock[cpu_id], flags);
}

void sched_remove_task(struct task* task){
    if(!task)
        return;

    // Same story as task_sched
    int_flags flags;
    spinlock_lock_intsave(&__percpu_runqueue_lock[task->cpu_id], &flags);
    list_del(&task->tasks_runnable);
    spinlock_unlock_intrestore(&__percpu_runqueue_lock[task->cpu_id], flags);
}

struct task* get_current_task(void){
    return percpu_read(current_task);
}

void schedule(void){
    int_flags flags = save_and_disable_interrupts();

    struct task *current = percpu_read(current_task);
    struct task *idle = &this_core_read(idle_task);
    struct task *next;

    spinlock_lock(&this_core_read(runqueue_lock));

    struct list_node *runqueue = &this_core_read(cpu_runqueue);

    // Round robin: the task that ran goes to the back, the front runs next.
    // A task that took itself off the runqueue (task_exit) isn't moved back
    if (current != idle && !list_empty(&current->tasks_runnable)) {
        list_del(&current->tasks_runnable);
        list_add_tail(&current->tasks_runnable, runqueue);
    }

    if (list_empty(runqueue))
        next = idle;
    else
        next = container_of(runqueue->next, struct task, tasks_runnable);

    spinlock_unlock(&this_core_read(runqueue_lock));
    
    // If next == current there's nothing else to run, just continue
    if (next != current) {
        // Nobody waits for a task without a parent, so it's freed right away
        if (current->state == TASK_ZOMBIE && !current->parent)
            this_core_write(dead_task, current);

        // This is necessary to support user tasks in the future
        // as an interrupt from user mode pushes its frame at rsp0, which must
        // be the running task's kernel stack
        if (next->kernel_stack_base)
            percpu_read(tss)->rsp0 = (uint64_t)next->kernel_stack_base + KERNEL_STACK_SIZE;

        percpu_write(current_task, next);
        context_switch(&current->cpu_context, &next->cpu_context);
        // Running again, a later schedule() on this CPU switched back to us

        // A task cannot reap itself so we let the task we switched to do it
        reap_dead_task();
    }

    restore_interrupts(flags);
}

// Called right after every switch (new tasks call it from the trampoline),
void reap_dead_task(void){
    struct task *dead = this_core_read(dead_task);
    if (!dead)
        return;

    this_core_write(dead_task, NULL);
    task_destroy(dead);
}

static void debug_print_runqueue(int cpu_id) {
    kprintf("=== CPU %d Runqueue ===\n", cpu_id);
    
    spinlock_lock(&__percpu_runqueue_lock[cpu_id]);
    
    struct list_node *runqueue = &__percpu_cpu_runqueue[cpu_id];
    
    if (list_empty(runqueue)) {
        kprintf("  Runqueue is EMPTY\n");
        spinlock_unlock(&__percpu_runqueue_lock[cpu_id]);
        return;
    }
    
    int count = 0;
    struct list_node *current = runqueue->next;
    
    kprintf("  Runqueue head: %p (next: %p, prev: %p)\n", 
            runqueue, runqueue->next, runqueue->prev);
    
    while (current != runqueue) {
        struct task *task = container_of(current, struct task, tasks_runnable);
        kprintf("  [%d] Task PID: %d, addr: %p, node: %p (next: %p, prev: %p)\n", 
                count, task->pid, task, current, current->next, current->prev);
        
        current = current->next;
        count++;
        
        // Safety check to prevent infinite loops
        if (count > 100) {
            kprintf("  ERROR: Runqueue traversal exceeded 100 nodes - possible corruption!\n");
            break;
        }
    }
    
    kprintf("  Total tasks in runqueue: %d\n", count);
    spinlock_unlock(&__percpu_runqueue_lock[cpu_id]);
}

// Helper to print all CPU runqueues
void debug_print_all_runqueues(void) {
    for (int i = 0; i < MAX_CORES; i++) {
        debug_print_runqueue(i);
    }
}
