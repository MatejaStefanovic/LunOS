#ifndef __KERNEL_GDT_H
#define __KERNEL_GDT_H

#define NUM_OF_ENTRIES 10

// GDT layout, the index is the slot in global_descr_table
// Intentionally follows segment selector values used in Linux
// so that syscalls like ptrace could be implemented properly
#define GDT_NULL_INDEX          0
#define GDT_KERNEL_CODE_INDEX   2
#define GDT_KERNEL_DATA_INDEX   3
#define GDT_USER32_CODE_INDEX   4
#define GDT_USER_DATA_INDEX     5
#define GDT_USER_CODE_INDEX     6
#define GDT_TSS_INDEX           8   // TSS descriptor is 16 bytes (takes slots 8 and 9)

// A segment selector is the byte offset of the entry in the GDT (index * 8)
// with the low 2 bits holding the requested privilege level (RPL)
#define KERNEL_CODE_SELECTOR    (GDT_KERNEL_CODE_INDEX * 8)    // 0x10
#define KERNEL_DATA_SELECTOR    (GDT_KERNEL_DATA_INDEX * 8)    // 0x18
#define USER32_CODE_SELECTOR    (GDT_USER32_CODE_INDEX * 8)    // 0x20 (0x23 with RPL 3)
#define USER_DATA_SELECTOR      (GDT_USER_DATA_INDEX * 8)      // 0x28 (0x2b with RPL 3)
#define USER_CODE_SELECTOR      (GDT_USER_CODE_INDEX * 8)      // 0x30 (0x33 with RPL 3)
#define TSS_SELECTOR            (GDT_TSS_INDEX * 8)            // 0x40
#define SELECTOR_RPL_MASK       0x3

// Interrupt Stack Table slot used for double faults, so a fault caused by a
// broken stack still gets a working one
#define DOUBLE_FAULT_IST        1
#define DOUBLE_FAULT_STACK_SIZE 16384

// GDT access bytes: Present | DPL (ring) | descriptor type | segment type
#define GDT_ACCESS_KERNEL_CODE  0x9A    // present, ring 0, code, executable + readable
#define GDT_ACCESS_KERNEL_DATA  0x92    // present, ring 0, data, writable
#define GDT_ACCESS_USER_CODE    0xFA    // present, ring 3, code, executable + readable
#define GDT_ACCESS_USER_DATA    0xF2    // present, ring 3, data, writable
#define GDT_ACCESS_TSS          0x89    // present, ring 0, 64-bit TSS (available)

// GDT granularity byte flags (upper nibble)
#define GDT_FLAG_LONG_MODE      0x20    // L bit: 64-bit code segment

#ifndef __ASSEMBLER__

#include <stdint.h>
#include <stddef.h>
#include <kernel/compiler.h>

// Standard GDT entry (8 bytes)
struct gdt_entry {
    uint16_t limit_lower;
    uint16_t base_lower;
    uint8_t base_middle;
    uint8_t access;
    uint8_t granularity;
    uint8_t base_higher;    
} _packed;

struct tss_descriptor {
    uint16_t limit_lower;
    uint16_t base_lower;
    uint8_t base_middle;
    uint8_t access;       
    uint8_t granularity;
    uint8_t base_high;
    uint32_t base_upper;  // Upper 32 bits of base (64-bit only)
    uint32_t reserved;    // Must be zero
} _packed;

struct gdt_ptr {
    uint16_t limit;
    uint64_t base;
} _packed;


struct task_state_seg {
    uint32_t reserved1;
    uint64_t rsp0;          // ring 0 stack ptr
    uint64_t rsp1;          // ring 1 stack ptr
    uint64_t rsp2;
    uint64_t reserved2;
    uint64_t ist1;          // Interrupt Stack Table entries
    uint64_t ist2;
    uint64_t ist3;
    uint64_t ist4;
    uint64_t ist5;
    uint64_t ist6;
    uint64_t ist7;
    uint64_t reserved3;
    uint16_t reserved4;
    uint16_t iomap_base;  // I/O map base address
} _packed;

struct global_descr_table {
    struct gdt_entry entries[GDT_TSS_INDEX];
    struct tss_descriptor tss_desc;
} _packed;

_Static_assert(sizeof(struct global_descr_table) == NUM_OF_ENTRIES * 8, "GDT size doesn't match NUM_OF_ENTRIES");
// syscall loads kernel SS from kernel CS + 8, sysret loads user SS from
// USER32_CODE + 8 and user CS from USER32_CODE + 16
_Static_assert(KERNEL_DATA_SELECTOR == KERNEL_CODE_SELECTOR + 8, "syscall needs kernel data right after kernel code");
_Static_assert(USER_DATA_SELECTOR == USER32_CODE_SELECTOR + 8, "sysret needs user data at USER32_CODE + 8");
_Static_assert(USER_CODE_SELECTOR == USER32_CODE_SELECTOR + 16, "sysret needs user code at USER32_CODE + 16");

extern void reload_gdt(const struct gdt_ptr *gdtr);
// Builds and loads the GDT and TSS of one CPU, each CPU has its own
void init_gdt(uint32_t cpu_id);
struct task_state_seg *get_tss(uint32_t cpu_id);

#endif // __ASSEMBLER__

#endif
