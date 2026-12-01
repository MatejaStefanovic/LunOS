#include <kernel/kstack.h>
#include <kernel/tasks.h>
#include <kernel/vmm.h>
#include <kernel/pmm.h>
#include <kernel/spinlock.h>
#include <kernel/klogging.h>

_Static_assert(PAGE_SIZE + KERNEL_STACK_SIZE <= KERNEL_STACK_SLOT_SIZE,
               "a kernel stack and its guard page don't fit in a slot");

#define STACK_PAGES (KERNEL_STACK_SIZE / PAGE_SIZE)

// One bit per slot, set while the slot holds a stack
static uint64_t slot_bitmap[KERNEL_STACK_SLOTS / 64];
static DEFINE_SPINLOCK(slot_lock);

static int alloc_slot(void){
    int slot = -1;
    int_flags flags;
    spinlock_lock_intsave(&slot_lock, &flags);
    for(int word = 0; word < KERNEL_STACK_SLOTS / 64; word++){
        if(slot_bitmap[word] != UINT64_MAX){
            // Count the trailing zeroes, count to the lowest bit that's 0
            int bit = __builtin_ctzll(~slot_bitmap[word]);
            slot_bitmap[word] |= 1UL << bit;
            slot = word * 64 + bit;
            break;
        }
    }
    spinlock_unlock_intrestore(&slot_lock, flags);
    return slot;
}

static void free_slot(int slot){
    int_flags flags;
    spinlock_lock_intsave(&slot_lock, &flags);
    slot_bitmap[slot / 64] &= ~(1UL << (slot % 64));
    spinlock_unlock_intrestore(&slot_lock, flags);
}

// The guard page is the slot's first page, the stack starts right above it
static uint64_t slot_stack_base(int slot){
    return KERNEL_STACK_REGION + (uint64_t)slot * KERNEL_STACK_SLOT_SIZE + PAGE_SIZE;
}

// Unmaps and frees the first page_count pages of a stack
static void release_pages(uint64_t base, int page_count){
    struct addr_space *kernel_as = get_kernel_as();
    for(int page = 0; page < page_count; page++){
        uint64_t virt_address = base + (uint64_t)page * PAGE_SIZE;
        uint64_t phys_address = vmm_virt_to_phys(kernel_as, virt_address);
        vmm_unmap_page(kernel_as, virt_address);
        pmm_free_page(phys_address);
    }
}

void *kernel_stack_alloc(void){
    int slot = alloc_slot();
    if(slot < 0){
        KERROR("Out of kernel stack slots\n");
        return NULL;
    }

    uint64_t base = slot_stack_base(slot);
    struct addr_space *kernel_as = get_kernel_as();
    for(int page = 0; page < STACK_PAGES; page++){
        uint64_t phys_address = pmm_alloc_page();
        if(!phys_address || vmm_map_page(kernel_as, base + (uint64_t)page * PAGE_SIZE,
                                         phys_address, PTE_PRESENT | PTE_WRITABLE) != 0){
            // Got a physical page but was unable to map it 
            if(phys_address)
                pmm_free_page(phys_address);
            release_pages(base, page);
            free_slot(slot);
            return NULL;
        }
    }
    return (void *)base;
}

// Only this CPU's TLB is flushed, which assumes tasks never change CPUs,
// once they can, the other CPUs need flushing too (a TLB shootdown)
void kernel_stack_free(void *base){
    uint64_t base_address = (uint64_t)base;
    int slot = (int)((base_address - PAGE_SIZE - KERNEL_STACK_REGION) / KERNEL_STACK_SLOT_SIZE);

    release_pages(base_address, STACK_PAGES);
    free_slot(slot);
}

bool kernel_stack_is_guard(uint64_t addr){
    uint64_t region_end = KERNEL_STACK_REGION + (uint64_t)KERNEL_STACK_SLOTS * KERNEL_STACK_SLOT_SIZE;
    if(addr < KERNEL_STACK_REGION || addr >= region_end)
        return false;

    uint64_t offset_in_slot = (addr - KERNEL_STACK_REGION) % KERNEL_STACK_SLOT_SIZE;
    return offset_in_slot < PAGE_SIZE || offset_in_slot >= PAGE_SIZE + KERNEL_STACK_SIZE;
}
