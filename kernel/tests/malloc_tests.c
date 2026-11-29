#include <tests/ktest.h>
#include <kernel/pmm.h>
#include <klib/string.h>
#include <stdint.h>
#include <stddef.h>

// Every byte depends on its position and the seed, so overlapping blocks
// or stray writes show up as a mismatch anywhere in the buffer
static void fill_pattern(void *ptr, size_t size, uint8_t seed){
    uint8_t *p = ptr;
    for(size_t i = 0; i < size; i++)
        p[i] = (uint8_t)(seed + i * 7);
}

static bool check_pattern(const void *ptr, size_t size, uint8_t seed){
    const uint8_t *p = ptr;
    for(size_t i = 0; i < size; i++)
        if(p[i] != (uint8_t)(seed + i * 7))
            return false;
    return true;
}

static uint32_t lcg_next(uint32_t *seed){
    *seed = *seed * 1103515245 + 12345;
    return *seed;
}

KTEST(kmalloc_basic_sizes, KTEST_EARLY) {
    size_t sizes[] = { 64, 1024, 4096 };
    for(size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++){
        void *p = kmalloc(sizes[i]);
        KTEST_ASSERT_NE(p, NULL);
        fill_pattern(p, sizes[i], (uint8_t)i);
        KTEST_ASSERT(check_pattern(p, sizes[i], (uint8_t)i));
        kfree(p);
    }
}

KTEST(kmalloc_zero_and_kfree_null, KTEST_EARLY) {
    KTEST_ASSERT_EQ(kmalloc(0), NULL);  // prints an expected KWARN
    kfree(NULL);                        // must be a harmless no-op
}

KTEST(kmalloc_live_blocks_dont_overlap, KTEST_EARLY) {
    void *ptrs[10];
    for(int i = 0; i < 10; i++){
        ptrs[i] = kmalloc(128 + i * 32);
        KTEST_ASSERT_NE(ptrs[i], NULL);
        fill_pattern(ptrs[i], 128 + i * 32, (uint8_t)(i * 13));
    }
    for(int i = 0; i < 10; i++){
        KTEST_ASSERT(check_pattern(ptrs[i], 128 + i * 32, (uint8_t)(i * 13)));
        kfree(ptrs[i]);
    }
}

KTEST(kmalloc_large_blocks, KTEST_EARLY) {
    size_t sizes[] = { 8192, 16384, 32768, 65536, 131072 };
    for(size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++){
        void *p = kmalloc(sizes[i]);
        KTEST_ASSERT_NE(p, NULL);
        fill_pattern(p, sizes[i], (uint8_t)(0xA0 + i));
        KTEST_ASSERT(check_pattern(p, sizes[i], (uint8_t)(0xA0 + i)));
        kfree(p);
    }
}

KTEST(kmalloc_refills_freed_holes, KTEST_EARLY) {
    void *ptrs[20];
    for(int i = 0; i < 20; i++){
        ptrs[i] = kmalloc(64);
        KTEST_ASSERT_NE(ptrs[i], NULL);
        fill_pattern(ptrs[i], 64, (uint8_t)i);
    }
    // Free every other block, then allocate into the holes again
    for(int i = 1; i < 20; i += 2)
        kfree(ptrs[i]);
    for(int i = 1; i < 20; i += 2){
        ptrs[i] = kmalloc(64);
        KTEST_ASSERT_NE(ptrs[i], NULL);
        fill_pattern(ptrs[i], 64, (uint8_t)(i + 100));
    }
    for(int i = 0; i < 20; i++){
        uint8_t seed = (i % 2) ? (uint8_t)(i + 100) : (uint8_t)i;
        KTEST_ASSERT(check_pattern(ptrs[i], 64, seed));
        kfree(ptrs[i]);
    }
}

KTEST(kmalloc_alignment_and_boundaries, KTEST_EARLY) {
    size_t sizes[] = {
        1, 2, 3, 4, 7, 8, 9, 15, 16, 17,
        31, 32, 33, 63, 64, 65, 127, 128, 129,
        255, 256, 257, 511, 512, 513, 1023, 1024, 1025,
        2047, 2048, 2049, 4095, 4096, 4097
    };
    for(size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++){
        void *p = kmalloc(sizes[i]);
        KTEST_ASSERT_NE(p, NULL);
        KTEST_ASSERT_EQ((uintptr_t)p % 8, 0);
        fill_pattern(p, sizes[i], (uint8_t)i);
        KTEST_ASSERT(check_pattern(p, sizes[i], (uint8_t)i));
        kfree(p);
    }
}

#define STRESS_ALLOC_COUNT 1000
KTEST(kmalloc_stress_many_live_blocks, KTEST_EARLY) {
    static void *ptrs[STRESS_ALLOC_COUNT];
    for(int i = 0; i < STRESS_ALLOC_COUNT; i++){
        size_t size = 16 + (i % 512);
        ptrs[i] = kmalloc(size);
        KTEST_ASSERT_NE(ptrs[i], NULL);
        fill_pattern(ptrs[i], size, (uint8_t)i);
    }
    for(int i = 0; i < STRESS_ALLOC_COUNT; i++){
        KTEST_ASSERT(check_pattern(ptrs[i], 16 + (i % 512), (uint8_t)i));
        kfree(ptrs[i]);
    }
}

#define RANDOM_ALLOC_COUNT 500
KTEST(kmalloc_stress_random_sizes, KTEST_EARLY) {
    static void *ptrs[RANDOM_ALLOC_COUNT];
    static size_t sizes[RANDOM_ALLOC_COUNT];
    uint32_t seed = 12345;
    for(int i = 0; i < RANDOM_ALLOC_COUNT; i++){
        sizes[i] = 1 + (lcg_next(&seed) % 8192);
        ptrs[i] = kmalloc(sizes[i]);
        KTEST_ASSERT_NE(ptrs[i], NULL);
        fill_pattern(ptrs[i], sizes[i], (uint8_t)i);
    }
    // Verify and free in reverse order
    for(int i = RANDOM_ALLOC_COUNT - 1; i >= 0; i--){
        KTEST_ASSERT(check_pattern(ptrs[i], sizes[i], (uint8_t)i));
        kfree(ptrs[i]);
    }
}

KTEST(kmalloc_stress_alloc_free_cycles, KTEST_EARLY) {
    void *ptrs[50];
    for(int cycle = 0; cycle < 100; cycle++){
        for(int i = 0; i < 50; i++){
            ptrs[i] = kmalloc(32 + i * 16);
            KTEST_ASSERT_NE(ptrs[i], NULL);
            fill_pattern(ptrs[i], 32 + i * 16, (uint8_t)(cycle + i));
        }
        for(int i = 0; i < 50; i++){
            KTEST_ASSERT(check_pattern(ptrs[i], 32 + i * 16, (uint8_t)(cycle + i)));
            kfree(ptrs[i]);
        }
    }
}

#define MIXED_COUNT 200
KTEST(kmalloc_stress_mixed_small_large, KTEST_EARLY) {
    static void *small[MIXED_COUNT];
    static void *large[MIXED_COUNT / 10];
    for(int i = 0; i < MIXED_COUNT; i++){
        small[i] = kmalloc(8 + (i % 128));
        KTEST_ASSERT_NE(small[i], NULL);
        fill_pattern(small[i], 8 + (i % 128), (uint8_t)i);

        // Every 10th round also a large (buddy) block
        if(i % 10 == 0){
            large[i / 10] = kmalloc(4096 + i * 100);
            KTEST_ASSERT_NE(large[i / 10], NULL);
            fill_pattern(large[i / 10], 4096 + i * 100, (uint8_t)(i + 1));
        }
    }
    for(int i = 0; i < MIXED_COUNT; i++){
        KTEST_ASSERT(check_pattern(small[i], 8 + (i % 128), (uint8_t)i));
        kfree(small[i]);
        if(i % 10 == 0){
            KTEST_ASSERT(check_pattern(large[i / 10], 4096 + i * 100, (uint8_t)(i + 1)));
            kfree(large[i / 10]);
        }
    }
}

// 64 x 1 MiB live at once (each is a 2 MiB buddy block because of the header)
KTEST(kmalloc_many_megabyte_blocks, KTEST_EARLY) {
    static void *chunks[64];
    const size_t chunk_size = 1024 * 1024;
    for(int i = 0; i < 64; i++){
        chunks[i] = kmalloc(chunk_size);
        KTEST_ASSERT_NE(chunks[i], NULL);
        ((uint8_t *)chunks[i])[0] = (uint8_t)i;
        ((uint8_t *)chunks[i])[chunk_size - 1] = (uint8_t)~i;
    }
    for(int i = 0; i < 64; i++){
        KTEST_ASSERT_EQ(((uint8_t *)chunks[i])[0], (uint8_t)i);
        KTEST_ASSERT_EQ(((uint8_t *)chunks[i])[chunk_size - 1], (uint8_t)~i);
        kfree(chunks[i]);
    }
}

// 10000 rounds of 20 random sized blocks (200k allocations)
KTEST(kmalloc_long_running_stability, KTEST_EARLY) {
    void *ptrs[20];
    size_t sizes[20];
    uint32_t seed = 54321;
    for(int cycle = 0; cycle < 10000; cycle++){
        for(int i = 0; i < 20; i++){
            sizes[i] = 8 + (lcg_next(&seed) % 1024);
            ptrs[i] = kmalloc(sizes[i]);
            KTEST_ASSERT_NE(ptrs[i], NULL);
            fill_pattern(ptrs[i], sizes[i], (uint8_t)(cycle + i));
        }
        for(int i = 0; i < 20; i++){
            KTEST_ASSERT(check_pattern(ptrs[i], sizes[i], (uint8_t)(cycle + i)));
            kfree(ptrs[i]);
        }
    }
}

// Holes of 32 bytes must not stop 128 byte allocations from succeeding
#define FRAG_BLOCKS 1000
KTEST(kmalloc_larger_blocks_after_fragmentation, KTEST_EARLY) {
    static void *ptrs[FRAG_BLOCKS];
    static void *larger[100];
    for(int i = 0; i < FRAG_BLOCKS; i++){
        ptrs[i] = kmalloc(32);
        KTEST_ASSERT_NE(ptrs[i], NULL);
        fill_pattern(ptrs[i], 32, (uint8_t)i);
    }
    for(int i = 1; i < FRAG_BLOCKS; i += 2)
        kfree(ptrs[i]);

    for(int i = 0; i < 100; i++){
        larger[i] = kmalloc(128);
        KTEST_ASSERT_NE(larger[i], NULL);
        fill_pattern(larger[i], 128, (uint8_t)(i + 50));
    }
    for(int i = 0; i < FRAG_BLOCKS; i += 2){
        KTEST_ASSERT(check_pattern(ptrs[i], 32, (uint8_t)i));
        kfree(ptrs[i]);
    }
    for(int i = 0; i < 100; i++){
        KTEST_ASSERT(check_pattern(larger[i], 128, (uint8_t)(i + 50)));
        kfree(larger[i]);
    }
}

// Exhausting memory must make kmalloc return NULL (expected "Buddy failed"
// error is printed), and memory must be usable again after freeing
KTEST(kmalloc_out_of_memory_recovers, KTEST_EARLY) {
    KTEST_EXPECT_ERRORS(1);             // "Buddy failed to allocate pages"
    static void *huge[100];
    const size_t huge_size = 10 * 1024 * 1024;
    int allocated = 0;
    while(allocated < 100){
        void *p = kmalloc(huge_size);
        if(!p)
            break;
        ((uint8_t *)p)[0] = 0xAA;
        ((uint8_t *)p)[huge_size - 1] = 0xBB;
        huge[allocated++] = p;
    }
    KTEST_ASSERT(allocated > 0);
    KTEST_ASSERT(allocated < 100);      // must have run out before 1 GB

    for(int i = 0; i < allocated; i++)
        kfree(huge[i]);

    void *p = kmalloc(1024);
    KTEST_ASSERT_NE(p, NULL);
    fill_pattern(p, 1024, 0xCC);
    KTEST_ASSERT(check_pattern(p, 1024, 0xCC));
    kfree(p);
}

// A rejected double free must not put the object on the free list twice,
// otherwise the next two allocations would get the same address
KTEST(kfree_double_free_is_rejected, KTEST_EARLY) {
    KTEST_EXPECT_ERRORS(1);             // the second kfree
    void *p = kmalloc(128);
    KTEST_ASSERT_NE(p, NULL);
    kfree(p);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wuse-after-free"
    kfree(p);                           // prints an expected double free error
#pragma GCC diagnostic pop

    void *a = kmalloc(128);
    void *b = kmalloc(128);
    KTEST_ASSERT_NE(a, NULL);
    KTEST_ASSERT_NE(b, NULL);
    KTEST_ASSERT_NE(a, b);
    kfree(a);
    kfree(b);
}

// The end magic is 8 bytes right after the data, it must end inside the
// buddy block, sizes just below each block boundary are the edge cases
KTEST(kmalloc_end_magic_fits_in_block, KTEST_EARLY) {
    for(int order = 0; order < 4; order++){
        size_t block = (size_t)PAGE_FRAME_SIZE << order;
        for(size_t size = block - 28; size <= block - 16; size++){
            uint8_t *p = kmalloc(size);
            KTEST_ASSERT_NE(p, NULL);
            struct alloc_header *header = (struct alloc_header *)(p - sizeof(struct alloc_header));
            uintptr_t block_end = (uintptr_t)header + ((size_t)PAGE_FRAME_SIZE << header->order);
            KTEST_ASSERT((uintptr_t)p + size + sizeof(uint64_t) <= block_end);
            kfree(p);
        }
    }
}

// An object that was freed and handed out again must be freeable, even if
// its first bytes were never written (they still hold the free poison)
KTEST(kfree_accepts_reallocated_object, KTEST_EARLY) {
    void *p = kmalloc(128);
    KTEST_ASSERT_NE(p, NULL);
    // Compared as an integer, a freed pointer can't be used, not even compared
    uintptr_t address = (uintptr_t)p;
    kfree(p);

    void *again = kmalloc(128);
    KTEST_ASSERT_EQ(again, address);    // slab free lists are LIFO
    kfree(again);                       // must not be taken for a double free

    void *third = kmalloc(128);
    KTEST_ASSERT_EQ(third, address);    // only true if the kfree above worked
    kfree(third);
}

// Sizes where header + size + end magic overflows size_t (or the block size
// doubling would overflow) must be rejected, not wrap into a tiny allocation
KTEST(kmalloc_rejects_overflowing_sizes, KTEST_EARLY) {
    size_t sizes[] = {
        SIZE_MAX, SIZE_MAX - 7, SIZE_MAX - 15, SIZE_MAX / 2 + 1,
        (size_t)1 << 40, (size_t)UINT32_MAX + 1, (size_t)UINT32_MAX,
    };
    int count = sizeof(sizes) / sizeof(sizes[0]);
    KTEST_EXPECT_ERRORS(count);         // one "over the limit" error each
    for(int i = 0; i < count; i++)
        KTEST_ASSERT_EQ(kmalloc(sizes[i]), NULL);
}
