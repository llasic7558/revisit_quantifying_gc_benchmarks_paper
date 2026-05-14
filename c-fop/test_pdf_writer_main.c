/* test_pdf_writer_main.c — round-trip a tiny doc and verify structure. */

#include "pdf_writer.h"
#include "fop.h"
#include "layout_block.h"
#include <stdio.h>
#include <string.h>

static int g_fail = 0, g_total = 0;

#define EXPECT_EQ_INT(a, b, msg) do { \
    g_total++; long _a=(long)(a), _b=(long)(b); \
    if (_a != _b) { fprintf(stderr, "  FAIL: %s: got %ld, expected %ld\n", (msg), _a, _b); g_fail++; } \
} while (0)

#define EXPECT_TRUE(c, msg) do { \
    g_total++; if (!(c)) { fprintf(stderr, "  FAIL: %s\n", (msg)); g_fail++; } \
} while (0)

static int file_contains(const char *path, const char *needle) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char *buf = malloc((size_t)n + 1);
    if (!buf) { fclose(f); return 0; }
    fread(buf, 1, (size_t)n, f);
    buf[n] = '\0';
    int found = strstr(buf, needle) != NULL;
    free(buf);
    fclose(f);
    return found;
}

static long file_size(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fclose(f);
    return n;
}

static void test_empty_doc(void) {
    fprintf(stderr, "test_empty_doc\n");
    pdf_doc_t *d = pdf_doc_new();
    error_context_t ec; fop_error_init(&ec);
    fop_status_t st = pdf_doc_write_file(d, "scratch/test_empty.pdf", false, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "write empty");
    EXPECT_TRUE(file_contains("scratch/test_empty.pdf", "%PDF-1.4"), "header");
    EXPECT_TRUE(file_contains("scratch/test_empty.pdf", "%%EOF"), "trailer");
    pdf_doc_free(d);
}

static void test_one_page_text(void) {
    fprintf(stderr, "test_one_page_text\n");
    error_context_t ec; fop_error_init(&ec);

    /* Build a fake page area: page → region → block → line → text("Hi") */
    area_t *page = area_new(AREA_PAGE);
    page->w = 595275; page->h = 841890;
    area_t *region = area_new(AREA_REGION);
    region->x = 56693; region->y = 56693;
    region->w = page->w - 113386; region->h = page->h - 113386;
    area_append_child(page, region);
    area_t *block = area_new(AREA_BLOCK);
    block->h = 12000;
    area_append_child(region, block);
    area_t *line = area_new(AREA_LINE);
    line->h = 12000;
    area_append_child(block, line);
    area_t *txt = area_new(AREA_TEXT);
    txt->text = TRACKED_STRDUP("Hi");
    txt->text_len = 2;
    txt->font_size_mpt = 12000;
    area_append_child(line, txt);

    pdf_doc_t *d = pdf_doc_new();
    fop_status_t st = pdf_doc_add_page(d, page, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "add_page");

    st = pdf_doc_write_file(d, "scratch/test_one_page.pdf", false, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "write");
    EXPECT_TRUE(file_contains("scratch/test_one_page.pdf", "/F1 12.0000 Tf"), "Tf operator");
    EXPECT_TRUE(file_contains("scratch/test_one_page.pdf", "(Hi) Tj"), "Tj operator");
    EXPECT_TRUE(file_size("scratch/test_one_page.pdf") > 200, "non-trivial size");

    area_free_recursive(page);
    pdf_doc_free(d);
}

static void test_string_escape(void) {
    fprintf(stderr, "test_string_escape\n");
    error_context_t ec; fop_error_init(&ec);
    area_t *page = area_new(AREA_PAGE);
    page->w = 595275; page->h = 841890;
    area_t *region = area_new(AREA_REGION);
    area_append_child(page, region);
    area_t *block = area_new(AREA_BLOCK);
    area_append_child(region, block);
    area_t *line = area_new(AREA_LINE);
    area_append_child(block, line);
    area_t *txt = area_new(AREA_TEXT);
    txt->text = TRACKED_STRDUP("a(b)c\\d");
    txt->text_len = 7;
    txt->font_size_mpt = 12000;
    area_append_child(line, txt);

    pdf_doc_t *d = pdf_doc_new();
    pdf_doc_add_page(d, page, &ec);
    pdf_doc_write_file(d, "scratch/test_escape.pdf", false, &ec);
    EXPECT_TRUE(file_contains("scratch/test_escape.pdf", "(a\\(b\\)c\\\\d)"), "escaped string");

    area_free_recursive(page);
    pdf_doc_free(d);
}

int main(void) {
    test_empty_doc();
    test_one_page_text();
    test_string_escape();
    fprintf(stderr, "\n%d/%d tests passed\n", g_total - g_fail, g_total);
    return g_fail == 0 ? 0 : 1;
}
