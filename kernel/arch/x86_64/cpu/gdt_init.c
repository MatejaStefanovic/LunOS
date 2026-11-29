#include <kernel/gdt_init.h>
#include <klib/string.h>

static struct global_descr_table gdt;
struct gdt_ptr gdtr;
static struct task_state_seg tss;
// Shared by every CPU until each one gets its own TSS
static uint8_t double_fault_stack[DOUBLE_FAULT_STACK_SIZE] _aligned(16);

static void load_tss(void) {
    size_t addr = (size_t)&tss;

    gdt.tss_desc.limit_lower = sizeof(struct task_state_seg) - 1;
    gdt.tss_desc.base_lower = (uint16_t)(addr & 0xFFFF);
    gdt.tss_desc.base_middle = (uint8_t)((addr >> 16) & 0xFF);
    gdt.tss_desc.access = GDT_ACCESS_TSS;
    gdt.tss_desc.granularity = 0;
    gdt.tss_desc.base_high = (uint8_t)((addr >> 24) & 0xFF);
    gdt.tss_desc.base_upper = (uint32_t)(addr >> 32);
    gdt.tss_desc.reserved = 0;
    
    asm volatile("ltr %0" : : "r"((uint16_t)TSS_SELECTOR) : "memory");
}

static void set_gdt_entry(int index, uint8_t access, uint8_t granularity){
    gdt.entries[index].limit_lower = 0;
    gdt.entries[index].base_lower = 0; 
    gdt.entries[index].base_middle = 0;
    gdt.entries[index].access = access;
    gdt.entries[index].granularity = granularity;
    gdt.entries[index].base_higher = 0;
}

void init_gdt(void){
    memset(&gdt, 0, sizeof(gdt));
    
    set_gdt_entry(GDT_NULL_INDEX, 0, 0);
    set_gdt_entry(GDT_KERNEL_CODE_INDEX, GDT_ACCESS_KERNEL_CODE, GDT_FLAG_LONG_MODE);
    set_gdt_entry(GDT_KERNEL_DATA_INDEX, GDT_ACCESS_KERNEL_DATA, 0);
    set_gdt_entry(GDT_USER_CODE_INDEX, GDT_ACCESS_USER_CODE, GDT_FLAG_LONG_MODE);
    set_gdt_entry(GDT_USER_DATA_INDEX, GDT_ACCESS_USER_DATA, 0);

    gdtr.limit = sizeof(struct global_descr_table) - 1;
    gdtr.base = (uint64_t)&gdt;

    reload_gdt();

    memset(&tss, 0, sizeof(struct task_state_seg));
    tss.ist1 = (uint64_t)&double_fault_stack[DOUBLE_FAULT_STACK_SIZE];
    load_tss();
}
