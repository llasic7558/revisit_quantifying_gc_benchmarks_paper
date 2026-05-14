#include "luindex.h"

int main(void)
{
    const char *line = "Anarchism\t28-MAY-2007 15:09:05.000\tAnarchism is a political philosophy";
    Document *doc = parse_linedoc_line(line, 0);
    if (!doc) { fprintf(stderr, "FAIL: parse returned NULL\n"); return 1; }
    int pass = 1;
    if (strcmp(doc->title, "Anarchism") != 0) { fprintf(stderr, "FAIL: title='%s'\n", doc->title); pass = 0; }
    if (strcmp(doc->date, "28-MAY-2007 15:09:05.000") != 0) { fprintf(stderr, "FAIL: date='%s'\n", doc->date); pass = 0; }
    if (strcmp(doc->body, "Anarchism is a political philosophy") != 0) { fprintf(stderr, "FAIL: body='%s'\n", doc->body); pass = 0; }
    if (doc->doc_id != 0) { fprintf(stderr, "FAIL: doc_id=%d\n", doc->doc_id); pass = 0; }
    document_free(doc);
    if (parse_linedoc_line(NULL, 0) != NULL) { fprintf(stderr, "FAIL: NULL\n"); pass = 0; }
    if (parse_linedoc_line("no tabs here", 0) != NULL) { fprintf(stderr, "FAIL: no-tab\n"); pass = 0; }
    if (pass) printf("PASS: all input parser tests passed\n");
    return pass ? 0 : 1;
}
