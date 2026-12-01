#include <kernel/vmm.h>
#include <kernel/pmm.h>
#include <klib/string.h>

static struct page_table* current_pml4 = NULL;
static uint64_t hhdm_offset;

static struct addr_space *kernel_as = NULL;

static struct page_table* get_current_pml4(void){
    if(!current_pml4){
        phys_addr cr3 = get_cr3();
        // We need to see where out higher half direct mapping starts and we 
        // get that info from limine
        current_pml4 = (struct page_table*)(cr3 + hhdm_offset);
    }
    return current_pml4; 
}

void vmm_free_page_table(struct page_table *pt){ 
    if(!pt){
        KERROR("Tried to free a NULL ptr\n");
        return;
    }
    uint64_t phys = (uint64_t)pt - hhdm_offset;
    pmm_free_page(phys);
}

static void free_pd_table(phys_addr pd_phys) {
    struct page_table *pd = (struct page_table*)(pd_phys + hhdm_offset);
    
    for (int i = 0; i < 512; i++) {
        if (pd->entries[i] & PTE_PRESENT) {
            phys_addr pt_phys = PTE_ADDR(pd->entries[i]);
            struct page_table *pt = (struct page_table*)(pt_phys + hhdm_offset);
            vmm_free_page_table(pt);  
        }
    }
    
    vmm_free_page_table(pd);
}

static void free_pdp_table(phys_addr pdp_phys) {
    struct page_table *pdp = (struct page_table*)(pdp_phys + hhdm_offset);
    
    for (int i = 0; i < 512; i++) {
        if (pdp->entries[i] & PTE_PRESENT) {
            free_pd_table(PTE_ADDR(pdp->entries[i]));
        }
    }
    
    vmm_free_page_table(pdp);  
}


int vmm_init(void){
    hhdm_offset = get_hhdm_offset();
    current_pml4 = get_current_pml4();

    kernel_as = kmalloc(sizeof(*kernel_as));
    
    if(!kernel_as){
        kprintf("Couldn't create kernel address space\n");
        return -1;
    }

    memset(kernel_as, 0, sizeof(*kernel_as));
    kernel_as->lock = (spinlock)SPINLOCK_INIT;

    if(!current_pml4){
        kprintf("PML4 is NULL\n");
        return -1;
    }

    kernel_as->pml4 = current_pml4;

    // Preallocate PML4 entries 256-511
    // so that later updates propagate to all tasks
    int preallocated = 0;
    for(int i = 256; i < 512; i++){
        if(kernel_as->pml4->entries[i] & PTE_PRESENT)
            continue;

        struct page_table *pdpt = vmm_alloc_page_table();
        if(!pdpt){
            KERROR("Couldn't pre-allocate kernel PDPT for PML4 entry %d\n", i);
            return -1;
        }

        phys_addr pdpt_phys = (phys_addr)pdpt - hhdm_offset;
        kernel_as->pml4->entries[i] = pdpt_phys | PTE_PRESENT | PTE_WRITABLE;
        preallocated++;
    }
    kprintf("Pre-allocated %d kernel PDPTs (PML4 entries 256-511)\n", preallocated);

    return 0;
}

struct addr_space *vmm_create_address_space(void){
    struct addr_space *as = kmalloc(sizeof(*as));
    if(!as){
        KERROR("Couldn't allocate memory for an address space\n");
        return NULL;
    }

    memset(as, 0, sizeof(*as));
    as->lock = (spinlock)SPINLOCK_INIT;

    as->pml4 = vmm_alloc_page_table();
    if(!as->pml4){
        KERROR("Couldn't allocate a page table for the address space\nFreeing...\n");
        kfree(as);
        return NULL;
    }

    if(!kernel_as){
        KWARN("Kernel address space somehow got destroyed?!\n");
        kprintf("Returning VA space without kernel mappings...\n");
        return as;
    }

    for(int i = 256; i < 512; i++)
        as->pml4->entries[i] = kernel_as->pml4->entries[i];
    
    return as;
}

void vmm_destroy_address_space(struct addr_space* as) {
    if (!as || as == kernel_as) {
        KERROR("Either tried to destroy kernel addr space or a NULL addr space\n");
        return;
    }
    
    for (int i = 0; i < 256; i++) {
        if (as->pml4->entries[i] & PTE_PRESENT) {
            free_pdp_table(PTE_ADDR(as->pml4->entries[i]));
        }
    }
    
    vmm_free_page_table(as->pml4);
    
    kfree(as);
}

void vmm_switch_address_space(struct addr_space* as) {
    if (!as || !as->pml4){ 
        KERROR("Cannot switch to a NULL address space\n");
        return;
    }
    phys_addr pml4_phys = (phys_addr)as->pml4 - hhdm_offset;
    set_cr3(pml4_phys);
}

struct page_table* vmm_alloc_page_table(void){
    phys_addr phys = pmm_alloc_page();
    if(phys == 0)
        return NULL;
    
    struct page_table *pt = (struct page_table*)(phys + hhdm_offset);
    memset(pt, 0, PAGE_SIZE);

    return pt;
}


page_table_entry* vmm_walk_page_table(struct addr_space *as, virt_addr vaddr, bool create) {
    if(!as || !as->pml4)
        return NULL;

    struct page_table* current = as->pml4;
    
    // Walk through PML4 -> PDP -> PD -> PT
    uint32_t indices[] = {
        PML4_INDEX(vaddr),
        PDP_INDEX(vaddr),
        PD_INDEX(vaddr),
        PT_INDEX(vaddr)
    };
    
    for (int level = 0; level < 4; level++) {
        uint32_t idx = indices[level];
        page_table_entry* entry = &current->entries[idx];
        
        if (level == 3) {
            // Last level - return pointer to PTE
            return entry;
        }
        
        if (!(*entry & PTE_PRESENT)) {
            if (!create) 
                return NULL;
            
            struct page_table* new_pt = vmm_alloc_page_table();
            if (!new_pt) 
                return NULL;
            
            // We only ever map user space programs as kernel uses HHDM
            // hence why we always add PTE_USER
            phys_addr phys = (phys_addr)new_pt - hhdm_offset;
            *entry = phys | PTE_PRESENT | PTE_WRITABLE | PTE_USER;    
        }
        
        // Move to next level
        phys_addr next_phys = PTE_ADDR(*entry);
        current = (struct page_table*)(next_phys + hhdm_offset);
    }
    
    return NULL; 
}

static int _vmm_map_page_no_flush(struct addr_space *as, virt_addr vaddr, 
        phys_addr paddr, uint64_t flags){

    if(!as){
        KERROR("Cannot map page, virtual adress space is NULL\n");
        return -1;
    }

    vaddr = vmm_page_align_down(vaddr); 
    paddr = vmm_page_align_down(paddr);

    page_table_entry *pte = vmm_walk_page_table(as, vaddr, true);
    
    if(!pte){
        KERROR("Cannot map page, page table entry is NULL\n");
        return -1;
    }
    
    if(*pte & PTE_PRESENT){
        KERROR("Cannot map page, this page table entry is already PRESENT\n");
        return -1;
    }

    *pte = paddr | flags | PTE_PRESENT;
    as->total_pages++;

    return 0;
}

int vmm_map_page(struct addr_space *as, virt_addr vaddr, 
        phys_addr paddr, uint64_t flags){

    if(!as){
        KERROR("Cannot map page, virtual adress space is NULL\n");
        return -1;
    }

    int_flags flags_saved;
    spinlock_lock_intsave(&as->lock, &flags_saved);
    int ret = _vmm_map_page_no_flush(as, vaddr, paddr, flags);
    spinlock_unlock_intrestore(&as->lock, flags_saved);
    if(ret != 0)
        return ret;

    vmm_flush_tlb_single(vmm_page_align_down(vaddr));
    return 0;
}

static int _vmm_unmap_page_no_flush(struct addr_space* as, virt_addr vaddr);

int vmm_map_range(struct addr_space *as, virt_addr vaddr, 
        phys_addr paddr, size_t size, uint64_t flags) {
    
    if(!as){
        KERROR("Cannot map pages, virtual adress space is NULL\n");
        return -1;
    }

    if (size == 0){ 
        KERROR("Tried to allocate nothing\n");
        return -1;
    }
    
    virt_addr vstart = vmm_page_align_down(vaddr);
    virt_addr vend = vmm_page_align_up(vaddr + size);
    phys_addr pstart = vmm_page_align_down(paddr);

    int_flags flags_saved;
    spinlock_lock_intsave(&as->lock, &flags_saved);
    for (virt_addr v = vstart, p = pstart; v < vend; v += PAGE_SIZE, p += PAGE_SIZE) {
        if (_vmm_map_page_no_flush(as, v, p, flags) != 0) {
            // Rollback on failure, not through vmm_unmap_range which would
            // take the lock we already hold
            for (virt_addr mapped = vstart; mapped < v; mapped += PAGE_SIZE)
                _vmm_unmap_page_no_flush(as, mapped);
            spinlock_unlock_intrestore(&as->lock, flags_saved);
            vmm_flush_tlb();
            return -1;
        }
    }
    spinlock_unlock_intrestore(&as->lock, flags_saved);
    vmm_flush_tlb();
    return 0;
}

static int _vmm_unmap_page_no_flush(struct addr_space* as, virt_addr vaddr) {
    if (!as) return -1;
    
    vaddr = vmm_page_align_down(vaddr);
    
    page_table_entry* pte = vmm_walk_page_table(as, vaddr, false);
    if (!pte || !(*pte & PTE_PRESENT)) {
        return -1; // Not mapped
    }
    
    *pte = 0;
    
    as->total_pages--;
    
    return 0;
}

int vmm_unmap_page(struct addr_space *as, virt_addr vaddr) {
    if (!as) return -1;

    int_flags flags;
    spinlock_lock_intsave(&as->lock, &flags);
    int ret = _vmm_unmap_page_no_flush(as, vaddr);
    spinlock_unlock_intrestore(&as->lock, flags);
    if (ret != 0)
        return ret;

    vmm_flush_tlb_single(vmm_page_align_down(vaddr));
    return 0;
}

int vmm_unmap_range(struct addr_space *as, virt_addr vaddr, size_t size) {
    if (!as || size == 0) return -1;
    
    virt_addr vstart = vmm_page_align_down(vaddr);
    virt_addr vend = vmm_page_align_up(vaddr + size);
    
    int_flags flags;
    spinlock_lock_intsave(&as->lock, &flags);
    for (virt_addr v = vstart; v < vend; v += PAGE_SIZE) {
        _vmm_unmap_page_no_flush(as, v);
    }
    spinlock_unlock_intrestore(&as->lock, flags);
    vmm_flush_tlb(); 
    return 0;
}

phys_addr vmm_virt_to_phys(struct addr_space *as, virt_addr vaddr) {
    if(!as)
        return 0;

    phys_addr phys = 0;
    int_flags flags;
    spinlock_lock_intsave(&as->lock, &flags);
    page_table_entry* pte = vmm_walk_page_table(as, vaddr, false);
    if (pte && (*pte & PTE_PRESENT))
        phys = PTE_ADDR(*pte) | PAGE_OFFSET(vaddr);
    spinlock_unlock_intrestore(&as->lock, flags);

    return phys;
}

bool vmm_is_mapped(struct addr_space *as, virt_addr vaddr) {
    return vmm_virt_to_phys(as, vaddr) != 0;
}

struct addr_space *get_kernel_as(void){
    return kernel_as;
}
