#include <tests/ktest.h>
#include <klib/string.h>
#include <klib/stdio.h>
#include <klib/utils.h>

KTEST(memset_fills_every_byte, KTEST_EARLY) {
    unsigned char buf[16];
    memset(buf, 0xAB, sizeof(buf));
    for (size_t i = 0; i < sizeof(buf); i++)
        KTEST_ASSERT_EQ(buf[i], 0xAB);
}

KTEST(memcpy_copies_exactly, KTEST_EARLY) {
    const char src[] = "lunos";
    char dst[8] = { 'x', 'x', 'x', 'x', 'x', 'x', 'x', 'x' };
    memcpy(dst, src, 5);
    KTEST_ASSERT_EQ(memcmp(dst, "lunos", 5), 0);
    KTEST_ASSERT_EQ(dst[5], 'x');   // nothing past size is touched
}

KTEST(memmove_handles_overlap, KTEST_EARLY) {
    char forward[] = "abcdef";
    memmove(forward + 2, forward, 4);           // dst after src
    KTEST_ASSERT_EQ(memcmp(forward, "ababcd", 6), 0);

    char backward[] = "abcdef";
    memmove(backward, backward + 2, 4);         // dst before src
    KTEST_ASSERT_EQ(memcmp(backward, "cdefef", 6), 0);
}

KTEST(memcmp_orders_bytes, KTEST_EARLY) {
    KTEST_ASSERT_EQ(memcmp("abc", "abc", 3), 0);
    KTEST_ASSERT(memcmp("abc", "abd", 3) < 0);
    KTEST_ASSERT(memcmp("abd", "abc", 3) > 0);
    KTEST_ASSERT(memcmp("\x01", "\xff", 1) < 0); // compared as unsigned
}

KTEST(strlen_counts_until_nul, KTEST_EARLY) {
    KTEST_ASSERT_EQ(strlen(""), 0);
    KTEST_ASSERT_EQ(strlen("kernel"), 6);
}

KTEST(strcmp_orders_strings, KTEST_EARLY) {
    KTEST_ASSERT_EQ(strcmp("same", "same"), 0);
    KTEST_ASSERT(strcmp("abc", "abd") < 0);
    KTEST_ASSERT(strcmp("abc", "ab") > 0);
    KTEST_ASSERT(strcmp("", "a") < 0);
}

KTEST(strchr_finds_char_and_terminator, KTEST_EARLY) {
    const char *s = "a/b/c";
    KTEST_ASSERT_EQ(strchr(s, '/'), s + 1);
    KTEST_ASSERT_EQ(strchr(s, 'c'), s + 4);
    KTEST_ASSERT_EQ(strchr(s, '\0'), s + 5);
    KTEST_ASSERT_EQ(strchr(s, 'z'), NULL);
}

KTEST(kstrtok_r_splits_path, KTEST_EARLY) {
    char path[] = "a/b//c";
    char *save;
    char *tok = kstrtok_r(path, "/", &save);
    KTEST_ASSERT_EQ(strcmp(tok, "a"), 0);
    tok = kstrtok_r(NULL, "/", &save);
    KTEST_ASSERT_EQ(strcmp(tok, "b"), 0);
    tok = kstrtok_r(NULL, "/", &save);
    KTEST_ASSERT_EQ(strcmp(tok, ""), 0);        // empty token between "//"
    tok = kstrtok_r(NULL, "/", &save);
    KTEST_ASSERT_EQ(strcmp(tok, "c"), 0);
    KTEST_ASSERT_EQ(kstrtok_r(NULL, "/", &save), NULL);
}

KTEST(itoa_formats_signed, KTEST_EARLY) {
    char buf[16];
    KTEST_ASSERT_EQ(itoa(0, buf), 1);
    KTEST_ASSERT_EQ(strcmp(buf, "0"), 0);
    KTEST_ASSERT_EQ(itoa(-42, buf), 3);
    KTEST_ASSERT_EQ(strcmp(buf, "-42"), 0);
    KTEST_ASSERT_EQ(itoa(2147483647, buf), 10);
    KTEST_ASSERT_EQ(strcmp(buf, "2147483647"), 0);
}

KTEST(ul_to_str_formats_unsigned, KTEST_EARLY) {
    char buf[24];
    KTEST_ASSERT_EQ(ul_to_str(0, buf), 1);
    KTEST_ASSERT_EQ(strcmp(buf, "0"), 0);
    KTEST_ASSERT_EQ(ul_to_str(18446744073709551615UL, buf), 20);
    KTEST_ASSERT_EQ(strcmp(buf, "18446744073709551615"), 0);
}

KTEST(ui64_to_hex_str_formats_uppercase, KTEST_EARLY) {
    char buf[20];
    KTEST_ASSERT_EQ(ui64_to_hex_str(0, buf), 1);
    KTEST_ASSERT_EQ(strcmp(buf, "0"), 0);
    KTEST_ASSERT_EQ(ui64_to_hex_str(0xDEADBEEF, buf), 8);
    KTEST_ASSERT_EQ(strcmp(buf, "DEADBEEF"), 0);
    KTEST_ASSERT_EQ(ui64_to_hex_str(0xFFFFFFFFFFFFFFFFULL, buf), 16);
    KTEST_ASSERT_EQ(strcmp(buf, "FFFFFFFFFFFFFFFF"), 0);
}
