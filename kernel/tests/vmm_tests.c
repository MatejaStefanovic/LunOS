#include <tests/ktest.h>
#include <kernel/vmm.h>
#include <kernel/pmm.h>
#include <kernel/smp.h>
#include <kernel/atomic.h>
#include <kernel/klogging.h>
#include <kernel/task_manager.h>

#define TEST_FLAGS (PTE_WRITABLE | PTE_USER)

// Test address spaces never get loaded into CR3 (except in the switch test),
// so the lower half virtual addresses below are free to use
#define TEST_VADDR      0x400000UL
#define TEST_RANGE      0x800000UL

KTEST(vmm_map_page_basic, KTEST_EARLY) {
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);
    phys_addr paddr = pmm_alloc_page();
    KTEST_ASSERT_NE(paddr, 0);

    KTEST_ASSERT_EQ(vmm_map_page(as, TEST_VADDR, paddr, TEST_FLAGS), 0);
    KTEST_ASSERT(vmm_is_mapped(as, TEST_VADDR));
    KTEST_ASSERT_EQ(vmm_virt_to_phys(as, TEST_VADDR), paddr);
    KTEST_ASSERT_EQ(vmm_virt_to_phys(as, TEST_VADDR + 0x123), paddr + 0x123);
    KTEST_ASSERT_EQ(as->total_pages, 1);

    page_table_entry *pte = vmm_walk_page_table(as, TEST_VADDR, false);
    KTEST_ASSERT_NE(pte, NULL);
    KTEST_ASSERT_EQ(*pte & (PTE_PRESENT | TEST_FLAGS), PTE_PRESENT | TEST_FLAGS);

    // The PTE must point at the same memory we wrote through the HHDM
    uint64_t *data = phys_to_virt(paddr);
    *data = 0xDEADBEEFCAFEBABE;
    KTEST_ASSERT_EQ(*(uint64_t *)phys_to_virt(PTE_ADDR(*pte)), 0xDEADBEEFCAFEBABE);

    vmm_destroy_address_space(as);
    pmm_free_page(paddr);
}

KTEST(vmm_new_address_space_shares_kernel_half, KTEST_EARLY) {
    struct addr_space *kernel_as = get_kernel_as();
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);

    for(int i = 0; i < 256; i++)
        KTEST_ASSERT_EQ(as->pml4->entries[i], 0);
    // vmm_init pre-allocates every kernel entry, so all must be present
    for(int i = 256; i < 512; i++){
        KTEST_ASSERT(as->pml4->entries[i] & PTE_PRESENT);
        KTEST_ASSERT_EQ(as->pml4->entries[i], kernel_as->pml4->entries[i]);
    }

    vmm_destroy_address_space(as);
}

KTEST(vmm_map_range_maps_every_page, KTEST_EARLY) {
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);
    // Only translations are checked, the frames are never accessed
    phys_addr base_paddr = 0x10000000;

    KTEST_ASSERT_EQ(vmm_map_range(as, TEST_RANGE, base_paddr, 4 * PAGE_SIZE, TEST_FLAGS), 0);
    for(size_t i = 0; i < 4; i++)
        KTEST_ASSERT_EQ(vmm_virt_to_phys(as, TEST_RANGE + i * PAGE_SIZE),
                        base_paddr + i * PAGE_SIZE);
    KTEST_ASSERT(!vmm_is_mapped(as, TEST_RANGE + 4 * PAGE_SIZE));
    KTEST_ASSERT_EQ(as->total_pages, 4);

    vmm_destroy_address_space(as);
}

KTEST(vmm_map_range_unaligned_covers_both_pages, KTEST_EARLY) {
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);

    // 0x10 bytes before a page boundary plus 0x20 bytes spans two pages
    virt_addr vaddr = TEST_RANGE + PAGE_SIZE - 0x10;
    KTEST_ASSERT_EQ(vmm_map_range(as, vaddr, 0x10000000, 0x20, TEST_FLAGS), 0);
    KTEST_ASSERT(vmm_is_mapped(as, TEST_RANGE));
    KTEST_ASSERT(vmm_is_mapped(as, TEST_RANGE + PAGE_SIZE));
    KTEST_ASSERT(!vmm_is_mapped(as, TEST_RANGE + 2 * PAGE_SIZE));
    KTEST_ASSERT_EQ(as->total_pages, 2);

    vmm_destroy_address_space(as);
}

KTEST(vmm_map_range_rolls_back_on_failure, KTEST_EARLY) {
    KTEST_EXPECT_ERRORS(1);
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);

    // Page 2 is already mapped, so mapping pages 0-3 fails half way
    virt_addr taken = TEST_RANGE + 2 * PAGE_SIZE;
    KTEST_ASSERT_EQ(vmm_map_page(as, taken, 0x20000000, TEST_FLAGS), 0);
    KTEST_ASSERT_NE(vmm_map_range(as, TEST_RANGE, 0x10000000, 4 * PAGE_SIZE, TEST_FLAGS), 0);

    KTEST_ASSERT(!vmm_is_mapped(as, TEST_RANGE));
    KTEST_ASSERT(!vmm_is_mapped(as, TEST_RANGE + PAGE_SIZE));
    KTEST_ASSERT_EQ(vmm_virt_to_phys(as, taken), 0x20000000);
    KTEST_ASSERT(!vmm_is_mapped(as, TEST_RANGE + 3 * PAGE_SIZE));
    KTEST_ASSERT_EQ(as->total_pages, 1);

    vmm_destroy_address_space(as);
}

KTEST(vmm_unmap_single_page, KTEST_EARLY) {
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);

    KTEST_ASSERT_EQ(vmm_map_page(as, TEST_VADDR, 0x10000000, TEST_FLAGS), 0);
    KTEST_ASSERT_EQ(vmm_unmap_page(as, TEST_VADDR), 0);
    KTEST_ASSERT(!vmm_is_mapped(as, TEST_VADDR));
    KTEST_ASSERT_EQ(vmm_virt_to_phys(as, TEST_VADDR), 0);
    KTEST_ASSERT_EQ(as->total_pages, 0);

    // The page table stays, only the entry is cleared
    page_table_entry *pte = vmm_walk_page_table(as, TEST_VADDR, false);
    KTEST_ASSERT_NE(pte, NULL);
    KTEST_ASSERT_EQ(*pte, 0);

    vmm_destroy_address_space(as);
}

KTEST(vmm_unmap_page_unaligned_address, KTEST_EARLY) {
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);

    KTEST_ASSERT_EQ(vmm_map_page(as, TEST_VADDR, 0x10000000, TEST_FLAGS), 0);
    KTEST_ASSERT_EQ(vmm_unmap_page(as, TEST_VADDR + 0x100), 0);
    KTEST_ASSERT(!vmm_is_mapped(as, TEST_VADDR));

    vmm_destroy_address_space(as);
}

KTEST(vmm_unmap_range_whole, KTEST_EARLY) {
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);

    KTEST_ASSERT_EQ(vmm_map_range(as, TEST_RANGE, 0x10000000, 5 * PAGE_SIZE, TEST_FLAGS), 0);
    KTEST_ASSERT_EQ(vmm_unmap_range(as, TEST_RANGE, 5 * PAGE_SIZE), 0);
    for(size_t i = 0; i < 5; i++)
        KTEST_ASSERT(!vmm_is_mapped(as, TEST_RANGE + i * PAGE_SIZE));
    KTEST_ASSERT_EQ(as->total_pages, 0);

    vmm_destroy_address_space(as);
}

KTEST(vmm_unmap_range_partial, KTEST_EARLY) {
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);

    // Map pages 0-5, unmap 1-3
    KTEST_ASSERT_EQ(vmm_map_range(as, TEST_RANGE, 0x10000000, 6 * PAGE_SIZE, TEST_FLAGS), 0);
    KTEST_ASSERT_EQ(vmm_unmap_range(as, TEST_RANGE + PAGE_SIZE, 3 * PAGE_SIZE), 0);

    for(size_t i = 0; i < 6; i++){
        bool should_be_mapped = (i == 0 || i >= 4);
        KTEST_ASSERT_EQ(vmm_is_mapped(as, TEST_RANGE + i * PAGE_SIZE), should_be_mapped);
    }
    KTEST_ASSERT_EQ(as->total_pages, 3);

    vmm_destroy_address_space(as);
}

KTEST(vmm_unmap_not_mapped, KTEST_EARLY) {
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);

    // A single page reports it, a range silently skips holes
    KTEST_ASSERT_NE(vmm_unmap_page(as, TEST_VADDR), 0);
    KTEST_ASSERT_EQ(vmm_unmap_range(as, TEST_VADDR, 4 * PAGE_SIZE), 0);
    KTEST_ASSERT_EQ(as->total_pages, 0);

    vmm_destroy_address_space(as);
}

KTEST(vmm_rejects_double_mapping, KTEST_EARLY) {
    KTEST_EXPECT_ERRORS(1);
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);

    KTEST_ASSERT_EQ(vmm_map_page(as, TEST_VADDR, 0x10000000, TEST_FLAGS), 0);
    KTEST_ASSERT_NE(vmm_map_page(as, TEST_VADDR, 0x20000000, TEST_FLAGS), 0);
    // The original mapping must be untouched
    KTEST_ASSERT_EQ(vmm_virt_to_phys(as, TEST_VADDR), 0x10000000);
    KTEST_ASSERT_EQ(as->total_pages, 1);

    vmm_destroy_address_space(as);
}

KTEST(vmm_rejects_bad_arguments, KTEST_EARLY) {
    // map_page(NULL) and map_range(size 0) KERROR, the unmaps fail quietly
    KTEST_EXPECT_ERRORS(2);
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);

    KTEST_ASSERT_NE(vmm_map_page(NULL, TEST_VADDR, 0x10000000, TEST_FLAGS), 0);
    KTEST_ASSERT_NE(vmm_map_range(as, TEST_VADDR, 0x10000000, 0, TEST_FLAGS), 0);
    KTEST_ASSERT_NE(vmm_unmap_range(NULL, TEST_VADDR, PAGE_SIZE), 0);
    KTEST_ASSERT_NE(vmm_unmap_range(as, TEST_VADDR, 0), 0);
    KTEST_ASSERT_EQ(as->total_pages, 0);

    vmm_destroy_address_space(as);
}

KTEST(vmm_data_survives_unmap_and_remap, KTEST_EARLY) {
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);
    phys_addr first = pmm_alloc_page();
    phys_addr second = pmm_alloc_page();
    KTEST_ASSERT_NE(first, 0);
    KTEST_ASSERT_NE(second, 0);
    *(uint64_t *)phys_to_virt(first) = 0xABCDEF1234567890;
    *(uint64_t *)phys_to_virt(second) = 0x1122334455667788;

    KTEST_ASSERT_EQ(vmm_map_page(as, TEST_VADDR, first, TEST_FLAGS), 0);
    KTEST_ASSERT_EQ(vmm_unmap_page(as, TEST_VADDR), 0);
    // Unmapping must not touch the frame itself
    KTEST_ASSERT_EQ(*(uint64_t *)phys_to_virt(first), 0xABCDEF1234567890);

    // Remap the same address to a different frame
    KTEST_ASSERT_EQ(vmm_map_page(as, TEST_VADDR, second, TEST_FLAGS), 0);
    KTEST_ASSERT_EQ(vmm_virt_to_phys(as, TEST_VADDR), second);
    page_table_entry *pte = vmm_walk_page_table(as, TEST_VADDR, false);
    KTEST_ASSERT_NE(pte, NULL);
    KTEST_ASSERT_EQ(*(uint64_t *)phys_to_virt(PTE_ADDR(*pte)), 0x1122334455667788);

    vmm_destroy_address_space(as);
    pmm_free_page(first);
    pmm_free_page(second);
}

// Loads the test address space into CR3 and accesses the page through the
// new mapping, safe because the kernel half is shared with the kernel's
KTEST(vmm_switched_address_space_uses_mapping, KTEST_EARLY) {
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);
    phys_addr paddr = pmm_alloc_page();
    KTEST_ASSERT_NE(paddr, 0);
    *(uint64_t *)phys_to_virt(paddr) = 0x5555AAAA5555AAAA;
    KTEST_ASSERT_EQ(vmm_map_page(as, TEST_VADDR, paddr, TEST_FLAGS), 0);

    volatile uint64_t *mapped = (volatile uint64_t *)TEST_VADDR;
    vmm_switch_address_space(as);
    uint64_t read_back = mapped[0];
    mapped[1] = 0x0123456789ABCDEF;
    vmm_switch_address_space(get_kernel_as());

    KTEST_ASSERT_EQ(read_back, 0x5555AAAA5555AAAA);
    KTEST_ASSERT_EQ(((uint64_t *)phys_to_virt(paddr))[1], 0x0123456789ABCDEF);

    vmm_destroy_address_space(as);
    pmm_free_page(paddr);
}

// Kernel mappings added after an address space was created must still show up
// in it, which is why vmm_init pre-allocates every kernel PML4 entry
#define TEST_KERNEL_VADDR 0xFFFFFE8000000000UL  // PML4 entry 509, unused

KTEST(vmm_later_kernel_mappings_reach_every_address_space, KTEST_EARLY) {
    struct addr_space *kernel_as = get_kernel_as();
    struct addr_space *as = vmm_create_address_space();
    KTEST_ASSERT_NE(as, NULL);
    KTEST_ASSERT(!vmm_is_mapped(kernel_as, TEST_KERNEL_VADDR));

    phys_addr paddr = pmm_alloc_page();
    KTEST_ASSERT_NE(paddr, 0);
    *(uint64_t *)phys_to_virt(paddr) = 0x1234567887654321;
    KTEST_ASSERT_EQ(vmm_map_page(kernel_as, TEST_KERNEL_VADDR, paddr, PTE_WRITABLE), 0);

    KTEST_ASSERT_EQ(vmm_virt_to_phys(as, TEST_KERNEL_VADDR), paddr);
    volatile uint64_t *mapped = (volatile uint64_t *)TEST_KERNEL_VADDR;
    vmm_switch_address_space(as);
    uint64_t read_back = *mapped;
    vmm_switch_address_space(kernel_as);
    KTEST_ASSERT_EQ(read_back, 0x1234567887654321);

    // The PD and PT created for it stay, kernel half tables are never freed
    KTEST_ASSERT_EQ(vmm_unmap_page(kernel_as, TEST_KERNEL_VADDR), 0);
    KTEST_ASSERT(!vmm_is_mapped(as, TEST_KERNEL_VADDR));
    vmm_destroy_address_space(as);
    pmm_free_page(paddr);
}

// Every CPU maps a page into the same fresh 2 MiB range at the same moment,
// so they all need the page table that range doesn't have yet. Without
// locking two CPUs can both create it and one table replaces the other
#define RACE_REGION         0xFFFFFD0000000000UL    // PML4 slot 506, unused
#define RACE_ROUNDS         64
#define RACE_RANGE_SIZE     (2UL * 1024 * 1024)
#define RACE_TIMEOUT_MS     20000

static struct ktest_workers race_workers;
static atomic race_arrivals;
static int race_cpus;

// All workers wait here until every one has arrived the same number of times
static void race_barrier(int *passed){
    (*passed)++;
    atomic_inc(&race_arrivals);
    while(atomic_read(&race_arrivals) < race_cpus * *passed)
        cpu_pause();
}

static void map_race_worker(void){
    ktest_task_start(&race_workers);
    struct addr_space *kernel_as = get_kernel_as();
    uint32_t cpu = get_current_core_id();
    int passed = 0;

    for(int round = 0; round < RACE_ROUNDS; round++){
        uint64_t range = RACE_REGION + (uint64_t)round * RACE_RANGE_SIZE;
        uint64_t phys_address = pmm_alloc_page();

        race_barrier(&passed);
        if(vmm_map_page(kernel_as, range + cpu * PAGE_SIZE, phys_address,
                        PTE_PRESENT | PTE_WRITABLE) != 0)
            KERROR("CPU %u: mapping failed in round %d\n", cpu, round);

        race_barrier(&passed);
        // Failures are KERRORs, which fail the test through the error count
        for(int other = 0; other < race_cpus; other++)
            if(!vmm_is_mapped(kernel_as, range + (uint64_t)other * PAGE_SIZE))
                KERROR("CPU %u: CPU %d's page lost in round %d\n", cpu, other, round);

        race_barrier(&passed);
        vmm_unmap_page(kernel_as, range + cpu * PAGE_SIZE);
        pmm_free_page(phys_address);
    }
    ktest_task_finish(&race_workers);
}

KTEST(vmm_concurrent_maps_keep_every_page, KTEST_LATE) {
    race_cpus = ktest_cpu_count();
    atomic_set(&race_arrivals, 0);
    ktest_workers_reset(&race_workers);

    for(int cpu = 0; cpu < race_cpus; cpu++)
        KTEST_ASSERT_NE(create_and_schedule_kernel_task_on_cpu(map_race_worker, cpu), NULL);
    KTEST_ASSERT(ktest_wait_for_workers(&race_workers, RACE_TIMEOUT_MS));
}
