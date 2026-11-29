#include <tests/ktest.h>
#include <ds/lists.h>
#include <kernel/atomic.h>

struct list_test_item {
    int value;
    struct list_node node;
};

// The list code is inline, without the barriers GCC (and sparse) would
// evaluate every assert at compile time instead of checking the real stores
static struct list_node head;
static struct list_node a, b, c;
static struct list_test_item items[3] = { { .value = 0 }, { .value = 1 }, { .value = 2 } };

KTEST(list_add_tail_keeps_order_both_ways, KTEST_EARLY) {
    list_init(&head);
    compiler_barrier();
    KTEST_ASSERT(list_empty(&head));
    for(int i = 0; i < 3; i++)
        list_add_tail(&items[i].node, &head);
    compiler_barrier();
    KTEST_ASSERT(!list_empty(&head));

    int expected = 0;
    for(struct list_node *n = head.next; n != &head; n = n->next)
        KTEST_ASSERT_EQ(container_of(n, struct list_test_item, node)->value, expected++);
    KTEST_ASSERT_EQ(expected, 3);

    for(struct list_node *n = head.prev; n != &head; n = n->prev)
        KTEST_ASSERT_EQ(container_of(n, struct list_test_item, node)->value, --expected);
    KTEST_ASSERT_EQ(expected, 0);
}

KTEST(list_del_unlinks_and_self_loops, KTEST_EARLY) {
    list_init(&head);
    list_add_tail(&a, &head);
    list_add_tail(&b, &head);
    list_add_tail(&c, &head);

    list_del(&b);
    compiler_barrier();
    KTEST_ASSERT_EQ(a.next, &c);
    KTEST_ASSERT_EQ(c.prev, &a);
    // The scheduler relies on a deleted node pointing at itself
    KTEST_ASSERT_EQ(b.next, &b);
    KTEST_ASSERT_EQ(b.prev, &b);

    list_del(&a);
    list_del(&c);
    compiler_barrier();
    KTEST_ASSERT(list_empty(&head));
    KTEST_ASSERT_EQ(head.prev, &head);
}
