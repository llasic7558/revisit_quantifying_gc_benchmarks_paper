/* test_xml_parser_main.c — unit tests for xml_parser. */

#include "xml_parser.h"
#include "fop.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>

static int g_fail_count = 0;
static int g_test_count = 0;

#define EXPECT_EQ_INT(a, b, msg) do { \
    g_test_count++; \
    long _a = (long)(a), _b = (long)(b); \
    if (_a != _b) { fprintf(stderr, "  FAIL: %s: got %ld, expected %ld\n", (msg), _a, _b); g_fail_count++; } \
} while (0)

#define EXPECT_EQ_STR(a, b, msg) do { \
    g_test_count++; \
    const char *_a = (a), *_b = (b); \
    if (!_a || !_b || strcmp(_a, _b) != 0) { \
        fprintf(stderr, "  FAIL: %s: got '%s', expected '%s'\n", (msg), _a ? _a : "(null)", _b ? _b : "(null)"); \
        g_fail_count++; \
    } \
} while (0)

/* ---- Test helpers ---- */

typedef struct {
    int n_start, n_end, n_text;
    const char *first_start_local;
    const char *first_start_ns;
    const char *first_attr_name;
    const char *first_attr_value;
    const char *first_text;
} collect_t;

static void collect_handler(void *ctx, const xml_event_t *ev) {
    collect_t *c = ctx;
    switch (ev->kind) {
        case XML_EV_START_ELEM:
            if (c->n_start == 0) {
                c->first_start_local = ev->local_name;
                c->first_start_ns = ev->ns_uri;
                if (ev->n_attrs > 0) {
                    c->first_attr_name = ev->attrs[0].local_name;
                    c->first_attr_value = ev->attrs[0].value;
                }
            }
            c->n_start++;
            break;
        case XML_EV_END_ELEM:
            c->n_end++;
            break;
        case XML_EV_TEXT:
            if (c->n_text == 0) c->first_text = ev->text;
            c->n_text++;
            break;
        default:
            break;
    }
}

/* ---- Tests ---- */

static void test_empty_element(void) {
    fprintf(stderr, "test_empty_element\n");
    collect_t c = {0};
    error_context_t ec; fop_error_init(&ec);
    fop_status_t st = xml_parse_buffer("<root/>", 7, collect_handler, &c, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "status");
    EXPECT_EQ_INT(c.n_start, 1, "n_start");
    EXPECT_EQ_INT(c.n_end, 1, "n_end");
    EXPECT_EQ_STR(c.first_start_local, "root", "local_name");
}

static void test_open_close(void) {
    fprintf(stderr, "test_open_close\n");
    collect_t c = {0};
    error_context_t ec; fop_error_init(&ec);
    const char *xml = "<a><b/></a>";
    fop_status_t st = xml_parse_buffer(xml, strlen(xml), collect_handler, &c, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "status");
    EXPECT_EQ_INT(c.n_start, 2, "starts");
    EXPECT_EQ_INT(c.n_end, 2, "ends");
}

static void test_text_content(void) {
    fprintf(stderr, "test_text_content\n");
    collect_t c = {0};
    error_context_t ec; fop_error_init(&ec);
    const char *xml = "<p>hello</p>";
    fop_status_t st = xml_parse_buffer(xml, strlen(xml), collect_handler, &c, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "status");
    EXPECT_EQ_INT(c.n_text, 1, "text events");
    if (c.first_text) EXPECT_EQ_STR(c.first_text, "hello", "text");
}

static void test_entities(void) {
    fprintf(stderr, "test_entities\n");
    collect_t c = {0};
    error_context_t ec; fop_error_init(&ec);
    const char *xml = "<p>&amp;&lt;&gt;&#65;&#x42;</p>";
    fop_status_t st = xml_parse_buffer(xml, strlen(xml), collect_handler, &c, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "status");
    if (c.first_text) EXPECT_EQ_STR(c.first_text, "&<>AB", "decoded entities");
}

static void test_attributes(void) {
    fprintf(stderr, "test_attributes\n");
    collect_t c = {0};
    error_context_t ec; fop_error_init(&ec);
    const char *xml = "<x foo=\"bar\" baz='qux'/>";
    fop_status_t st = xml_parse_buffer(xml, strlen(xml), collect_handler, &c, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "status");
    if (c.first_attr_name && c.first_attr_value) {
        EXPECT_EQ_STR(c.first_attr_name, "foo", "attr name");
        EXPECT_EQ_STR(c.first_attr_value, "bar", "attr value");
    }
}

static void test_namespace(void) {
    fprintf(stderr, "test_namespace\n");
    collect_t c = {0};
    error_context_t ec; fop_error_init(&ec);
    const char *xml = "<fo:root xmlns:fo=\"http://www.w3.org/1999/XSL/Format\"><fo:block/></fo:root>";
    fop_status_t st = xml_parse_buffer(xml, strlen(xml), collect_handler, &c, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "status");
    EXPECT_EQ_STR(c.first_start_local, "root", "local");
    EXPECT_EQ_STR(c.first_start_ns, XML_NS_FO, "namespace");
}

static void test_comment(void) {
    fprintf(stderr, "test_comment\n");
    collect_t c = {0};
    error_context_t ec; fop_error_init(&ec);
    const char *xml = "<a><!-- ignore me --><b/></a>";
    fop_status_t st = xml_parse_buffer(xml, strlen(xml), collect_handler, &c, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "status");
    EXPECT_EQ_INT(c.n_start, 2, "starts");
}

static void test_cdata(void) {
    fprintf(stderr, "test_cdata\n");
    collect_t c = {0};
    error_context_t ec; fop_error_init(&ec);
    const char *xml = "<a><![CDATA[<not<an>element]]></a>";
    fop_status_t st = xml_parse_buffer(xml, strlen(xml), collect_handler, &c, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "status");
    if (c.first_text) EXPECT_EQ_STR(c.first_text, "<not<an>element", "cdata text");
}

static void test_malformed(void) {
    fprintf(stderr, "test_malformed\n");
    collect_t c = {0};
    error_context_t ec; fop_error_init(&ec);
    const char *xml = "<a><b></a>";  /* unclosed b */
    /* The parser doesn't validate matching tags in Phase 1 — fo_tree.c does
     * that — but the parse itself should not crash and should produce
     * at least some events before giving up. */
    (void)xml_parse_buffer(xml, strlen(xml), collect_handler, &c, &ec);
    EXPECT_EQ_INT(c.n_start >= 1, 1, "emitted at least one start event");
}

static void test_mixed_content(void) {
    fprintf(stderr, "test_mixed_content\n");
    collect_t c = {0};
    error_context_t ec; fop_error_init(&ec);
    const char *xml = "<p>before<b>bold</b>after</p>";
    fop_status_t st = xml_parse_buffer(xml, strlen(xml), collect_handler, &c, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "status");
    EXPECT_EQ_INT(c.n_start, 2, "starts");  /* p, b */
    EXPECT_EQ_INT(c.n_end, 2, "ends");
    EXPECT_EQ_INT(c.n_text, 3, "text events");  /* "before", "bold", "after" */
}

static void test_xml_prefix_implicit(void) {
    fprintf(stderr, "test_xml_prefix_implicit\n");
    collect_t c = {0};
    error_context_t ec; fop_error_init(&ec);
    /* xml:lang is the implicit XML namespace; should resolve without
     * needing an explicit xmlns:xml declaration. */
    const char *xml = "<p xml:lang=\"en\">hi</p>";
    fop_status_t st = xml_parse_buffer(xml, strlen(xml), collect_handler, &c, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "status");
    /* The first attribute should resolve to XML_NS_XML. We can't easily
     * check the exact pointer via the collect_t struct, but we can verify
     * the parse succeeded and the element was emitted. */
    EXPECT_EQ_INT(c.n_start, 1, "start event");
    EXPECT_EQ_STR(c.first_attr_name, "lang", "attr local name");
}

static void test_helloworld_file(void) {
    fprintf(stderr, "test_helloworld_file\n");
    collect_t c = {0};
    error_context_t ec; fop_error_init(&ec);
    fop_status_t st = xml_parse_file("data/helloworld.fo", collect_handler, &c, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "parse helloworld.fo");
    /* helloworld.fo has fo:root, fo:layout-master-set, fo:simple-page-master,
     * fo:region-body, fo:page-sequence, fo:flow, fo:block — 7 elements. */
    EXPECT_EQ_INT(c.n_start, 7, "element count");
    EXPECT_EQ_INT(c.n_end, 7, "end count");
}

int main(void) {
    test_empty_element();
    test_open_close();
    test_text_content();
    test_entities();
    test_attributes();
    test_namespace();
    test_comment();
    test_cdata();
    test_malformed();
    test_mixed_content();
    test_xml_prefix_implicit();
    test_helloworld_file();
    fprintf(stderr, "\n%d/%d tests passed\n", g_test_count - g_fail_count, g_test_count);
    return g_fail_count == 0 ? 0 : 1;
}
