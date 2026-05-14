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
    char file_template[] = "/tmp/c_pmd_rules.XXXXXX";
    int fd;
    FILE *fp;
    JavaFile file;
    FileList files;
    ViolationList violations;
    int i, saw_content = 0, saw_required = 0;
    int saw_size_line = 0, saw_size_lines = 0;
    int saw_param_final = 0, saw_local_final = 0, saw_moved_param = 0, saw_moved_local = 0;
    int saw_dumber_false_positive = 0;

    fd = mkstemp(file_template);
    if (fd < 0)
        fail("mkstemps");
    fp = fdopen(fd, "w");
    if (!fp)
        fail("fdopen");

    /* Header comment on line 1 — PMD exempts the first file comment. */
    fputs("/* header comment */\n", fp);
    fputs("public class Demo {\n", fp);
    /* CommentContent: exact word "OMG" triggers; the second line contains
     * "dumber" which must NOT trigger the "dumb" rule (word-boundary check). */
    fputs("// OMG this is bad\n", fp);
    fputs("// the compiler is dumber than expected here\n", fp);
    fputs("int field;\n", fp);
    /* Block comment with 8 real lines (> maxLines=6) and one line that is
     * clearly longer than maxLineLength=80 after marker stripping. */
    fputs("/* multi\n", fp);
    fputs(" * this comment line is intentionally much longer than eighty characters so CommentSize should fire\n", fp);
    fputs(" * comment\n", fp);
    fputs(" * that\n", fp);
    fputs(" * keeps\n", fp);
    fputs(" * going\n", fp);
    fputs(" * and going\n", fp);
    fputs(" * further still\n", fp);
    fputs(" */\n", fp);
    fputs("public void run() {\n", fp);
    fputs("int stable = 1;\n", fp);
    fputs("int changing = 2;\n", fp);
    fputs("changing++;\n", fp);
    fputs("}\n", fp);
    fputs("public void compute(int keep, int mutate) {\n", fp);
    fputs("mutate++;\n", fp);
    fputs("System.out.println(keep);\n", fp);
    fputs("}\n", fp);
    fputs("}\n", fp);
    fclose(fp);

    if (!java_file_load(file_template, "Demo.java", 1, &file))
        fail("java_file_load");
    memset(&files, 0, sizeof(files));
    if (!file_list_add(&files, &file))
        fail("file_list_add");
    if (!run_rules(&files, &(PmdOptions){ .rulesets = "java-comments" }, &violations))
        fail("run_rules");
    violations_sort(&violations);
    for (i = 0; i < violations.count; i++) {
        const char *rule = violations.items[i].rule_name;
        const char *msg = violations.items[i].message;
        if (strcmp(rule, "CommentContent") == 0) {
            saw_content = 1;
            /* No CommentContent violation should be tied to the line
             * containing only "dumber". The exact banned word is "dumb"
             * and the match must be word-boundary aware. */
            if (violations.items[i].line == 4)
                saw_dumber_false_positive = 1;
        }
        if (strcmp(rule, "CommentRequired") == 0)
            saw_required = 1;
        if (strcmp(rule, "CommentSize") == 0) {
            if (strstr(msg, "Line too long"))
                saw_size_line = 1;
            if (strstr(msg, "Too many lines"))
                saw_size_lines = 1;
        }
    }
    if (!saw_content)
        fail("missing CommentContent violation for OMG");
    if (saw_dumber_false_positive)
        fail("contains_word_ci incorrectly matched 'dumb' inside 'dumber'");
    if (!saw_required)
        fail("missing CommentRequired violation for field");
    if (!saw_size_line)
        fail("missing CommentSize 'Line too long' violation");
    if (!saw_size_lines)
        fail("missing CommentSize 'Too many lines' violation");

    violations_free(&violations);
    if (!run_rules(&files, &(PmdOptions){ .rulesets = "java-basic" }, &violations))
        fail("run_rules finality");
    violations_sort(&violations);
    for (i = 0; i < violations.count; i++) {
        if (strcmp(violations.items[i].rule_name, "MethodArgumentCouldBeFinal") == 0
            && strstr(violations.items[i].message, "keep")) {
            saw_param_final = 1;
        }
        if (strcmp(violations.items[i].rule_name, "LocalVariableCouldBeFinal") == 0
            && strstr(violations.items[i].message, "stable")) {
            saw_local_final = 1;
        }
        if (strstr(violations.items[i].message, "mutate"))
            saw_moved_param = 1;
        if (strstr(violations.items[i].message, "changing"))
            saw_moved_local = 1;
    }
    if (!saw_param_final)
        fail("missing MethodArgumentCouldBeFinal violation");
    if (!saw_local_final)
        fail("missing LocalVariableCouldBeFinal violation");
    if (saw_moved_param)
        fail("reported reassigned parameter");
    if (saw_moved_local)
        fail("reported reassigned local");

    violations_free(&violations);
    file_list_free(&files);
    unlink(file_template);
    printf("test_rules_main: PASS\n");
    return 0;
}
