#define _DEFAULT_SOURCE

#include "pmd.h"
#include <unistd.h>

static void fail(const char *msg)
{
    fprintf(stderr, "FAIL: %s\n", msg);
    exit(1);
}

int main(void)
{
    char dir_template[] = "/tmp/c_pmd_scan.XXXXXX";
    char path1[512], path2[512];
    FileList list;
    FILE *fp;
    char *dir = mkdtemp(dir_template);

    if (!dir)
        fail("mkdtemp");
    snprintf(path1, sizeof(path1), "%s/A.java", dir);
    snprintf(path2, sizeof(path2), "%s/B.txt", dir);

    fp = fopen(path1, "w");
    if (!fp)
        fail("fopen A.java");
    fputs("class A {}\n", fp);
    fclose(fp);

    fp = fopen(path2, "w");
    if (!fp)
        fail("fopen B.txt");
    fputs("ignore\n", fp);
    fclose(fp);

    if (!scan_java_files(dir, &list))
        fail("scan_java_files");
    if (list.count != 1)
        fail("expected exactly one java file");
    if (strcmp(list.files[0].short_name, "A.java") != 0)
        fail("short name mismatch");
    file_list_free(&list);

    unlink(path1);
    unlink(path2);
    rmdir(dir);
    printf("test_scanner_main: PASS\n");
    return 0;
}
