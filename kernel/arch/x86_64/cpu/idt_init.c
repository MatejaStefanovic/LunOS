#include <kernel/idt_init.h>
#include <kernel/gdt_init.h>
#include <kernel/pic.h>
#include <kernel/isr_handler.h>
#include <kernel/klogging.h>
#include <klib/string.h>

static struct idt_entry_t idt[IDT_SIZE];
static struct idt_ptr idtr;

void create_gate_entry(uint8_t entry_index, isr_t handler, uint16_t seg_selector, uint8_t attributes){
    uint64_t handler_addr = (uint64_t)handler;
    
    idt[entry_index].isr_low = handler_addr & 0xFFFF;
    idt[entry_index].isr_mid = (handler_addr >> 16) & 0xFFFF;
    idt[entry_index].isr_high = (handler_addr >> 32) & 0xFFFFFFFF;
    idt[entry_index].kernel_cs = seg_selector;
    idt[entry_index].ist = 0;  // IST = 0 as we discussed
    idt[entry_index].attributes = attributes;
    idt[entry_index].reserved = 0;
}

void init_idt(void){ 
    kprintf("Initializing Interrupt table...\n");
    
    idtr.limit = sizeof(idt)-1;
    idtr.base = (uint64_t)&idt;
   
    memset(&idt, 0, sizeof(struct idt_entry_t)*256);
    
    pic_remap(PIC1_VECTOR_OFFSET, PIC2_VECTOR_OFFSET);
    disable_pic();

    for(int i = 0; i < IDT_EXCEPTION_COUNT; i++)
        create_gate_entry(i, isr_stub_table[i], KERNEL_CODE_SELECTOR, IDT_GATE_INTERRUPT);
    
    idt[EXCEPTION_DOUBLE_FAULT].ist = DOUBLE_FAULT_IST;
    
    setIdt(idtr.limit, idtr.base);

    KSUCCESS("Interrupt setup was successfull\n");  
}

void reload_idt(void) {
    setIdt(idtr.limit, idtr.base);
}

