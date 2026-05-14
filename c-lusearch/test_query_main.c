#include "lusearch.h"
#include <assert.h>

static int tests_passed = 0;

static void write_query_file(const char *path, const char *content)
{
    FILE *f = fopen(path, "w");
    assert(f);
    fputs(content, f);
    fclose(f);
}

static void test_load_single_file(void)
{
    write_query_file("/tmp/test_query.txt", "hello\nworld\nfoo\n");
    QuerySet *qs = query_load_file("/tmp/test_query.txt");
    assert(qs != NULL);
    assert(qs->count == 3);
    assert(strcmp(qs->terms[0], "hello") == 0);
    assert(strcmp(qs->terms[1], "world") == 0);
    assert(strcmp(qs->terms[2], "foo") == 0);
    query_set_free(qs);
    printf("  PASS: test_load_single_file\n");
    tests_passed++;
}

static void test_empty_file(void)
{
    write_query_file("/tmp/test_query_empty.txt", "");
    QuerySet *qs = query_load_file("/tmp/test_query_empty.txt");
    assert(qs != NULL);
    assert(qs->count == 0);
    query_set_free(qs);
    printf("  PASS: test_empty_file\n");
    tests_passed++;
}

static void test_trailing_newline(void)
{
    write_query_file("/tmp/test_query_trail.txt", "alpha\nbeta\n");
    QuerySet *qs = query_load_file("/tmp/test_query_trail.txt");
    assert(qs != NULL);
    assert(qs->count == 2);
    assert(strcmp(qs->terms[0], "alpha") == 0);
    assert(strcmp(qs->terms[1], "beta") == 0);
    query_set_free(qs);
    printf("  PASS: test_trailing_newline\n");
    tests_passed++;
}

static void test_load_directory(void)
{
    system("mkdir -p /tmp/test_queries");
    write_query_file("/tmp/test_queries/query0000.txt", "aaa\nbbb\n");
    write_query_file("/tmp/test_queries/query0001.txt", "ccc\nddd\neee\n");

    int count = 0;
    QuerySet *sets = query_load_sets("/tmp/test_queries", 10, &count);
    assert(sets != NULL);
    assert(count == 2);
    assert(sets[0].count == 2);
    assert(sets[1].count == 3);
    assert(strcmp(sets[0].terms[0], "aaa") == 0);
    assert(strcmp(sets[1].terms[2], "eee") == 0);
    query_sets_free(sets, count);

    system("rm -rf /tmp/test_queries");
    printf("  PASS: test_load_directory\n");
    tests_passed++;
}

static void test_load_max_sets(void)
{
    system("mkdir -p /tmp/test_queries2");
    write_query_file("/tmp/test_queries2/query0000.txt", "x\n");
    write_query_file("/tmp/test_queries2/query0001.txt", "y\n");
    write_query_file("/tmp/test_queries2/query0002.txt", "z\n");

    int count = 0;
    QuerySet *sets = query_load_sets("/tmp/test_queries2", 2, &count);
    assert(sets != NULL);
    assert(count == 2);
    query_sets_free(sets, count);

    system("rm -rf /tmp/test_queries2");
    printf("  PASS: test_load_max_sets\n");
    tests_passed++;
}

static void test_lowercase(void)
{
    write_query_file("/tmp/test_query_lc.txt", "Masashi\nOPENSTEP\nJeff\nhello\n");
    QuerySet *qs = query_load_file("/tmp/test_query_lc.txt");
    assert(qs != NULL);
    assert(qs->count == 4);
    assert(strcmp(qs->terms[0], "masashi") == 0);
    assert(strcmp(qs->terms[1], "openstep") == 0);
    assert(strcmp(qs->terms[2], "jeff") == 0);
    assert(strcmp(qs->terms[3], "hello") == 0);
    query_set_free(qs);
    printf("  PASS: test_lowercase\n");
    tests_passed++;
}

int main(void)
{
    printf("=== query.c tests ===\n");
    test_load_single_file();
    test_empty_file();
    test_trailing_newline();
    test_load_directory();
    test_load_max_sets();
    test_lowercase();
    printf("=== %d tests passed ===\n", tests_passed);
    return 0;
}
