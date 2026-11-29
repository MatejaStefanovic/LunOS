#include <kernel/gdt_init.h>
#include <kernel/smp.h>
#include <klib/string.h>

struct double_fault_stack {
    uint8_t bytes[DOUBLE_FAULT_STACK_SIZE];
} _aligned(16);

DEFINE_PER_CPU(struct global_descr_table, gdt) _aligned(16);
DEFINE_PER_CPU(struct task_state_seg, tss) _aligned(16);
DEFINE_PER_CPU(struct double_fault_stack, double_fault_stack);

static void load_tss(struct global_descr_table *gdt, struct task_state_seg *tss) {
    size_t addr = (size_t)tss;

    gdt->tss_desc.limit_lower = sizeof(struct task_state_seg) - 1;
    gdt->tss_desc.base_lower = (uint16_t)(addr & 0xFFFF);
    gdt->tss_desc.base_middle = (uint8_t)((addr >> 16) & 0xFF);
    gdt->tss_desc.access = GDT_ACCESS_TSS;
    gdt->tss_desc.granularity = 0;
    gdt->tss_desc.base_high = (uint8_t)((addr >> 24) & 0xFF);
    gdt->tss_desc.base_upper = (uint32_t)(addr >> 32);
    gdt->tss_desc.reserved = 0;
    
    asm volatile("ltr %0" : : "r"((uint16_t)TSS_SELECTOR) : "memory");
}

static void set_gdt_entry(struct global_descr_table *gdt, int index, uint8_t access, uint8_t granularity){
    gdt->entries[index].limit_lower = 0;
    gdt->entries[index].base_lower = 0; 
    gdt->entries[index].base_middle = 0;
    gdt->entries[index].access = access;
    gdt->entries[index].granularity = granularity;
    gdt->entries[index].base_higher = 0;
}

void init_gdt(uint32_t cpu_id){
    memset(&__percpu_gdt[cpu_id], 0, sizeof(struct global_descr_table));
    
    set_gdt_entry(&__percpu_gdt[cpu_id], GDT_NULL_INDEX, 0, 0);
    set_gdt_entry(&__percpu_gdt[cpu_id], GDT_KERNEL_CODE_INDEX, GDT_ACCESS_KERNEL_CODE, GDT_FLAG_LONG_MODE);
    set_gdt_entry(&__percpu_gdt[cpu_id], GDT_KERNEL_DATA_INDEX, GDT_ACCESS_KERNEL_DATA, 0);
    set_gdt_entry(&__percpu_gdt[cpu_id], GDT_USER_DATA_INDEX, GDT_ACCESS_USER_DATA, 0);
    set_gdt_entry(&__percpu_gdt[cpu_id], GDT_USER_CODE_INDEX, GDT_ACCESS_USER_CODE, GDT_FLAG_LONG_MODE);

    struct gdt_ptr gdtr = {
        .limit = sizeof(struct global_descr_table) - 1,
        .base = (uint64_t)&__percpu_gdt[cpu_id],
    };
    reload_gdt(&gdtr);

    memset(&__percpu_tss[cpu_id], 0, sizeof(struct task_state_seg));
    __percpu_tss[cpu_id].ist1 = (uint64_t)&__percpu_double_fault_stack[cpu_id].bytes[DOUBLE_FAULT_STACK_SIZE];
    
    // Past the TSS limit means no I/O bitmap, so user mode gets no I/O ports
    __percpu_tss[cpu_id].iomap_base = sizeof(struct task_state_seg);
    load_tss(&__percpu_gdt[cpu_id], &__percpu_tss[cpu_id]);
}

struct task_state_seg *get_tss(uint32_t cpu_id){
    return &__percpu_tss[cpu_id];
}
