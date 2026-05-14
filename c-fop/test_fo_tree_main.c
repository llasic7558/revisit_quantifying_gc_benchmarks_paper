/* test_fo_tree_main.c — unit tests for fo_tree builder. */

#include "fo_tree.h"
#include "fo_properties.h"
#include "fop.h"
#include <stdio.h>
#include <string.h>

static int g_fail = 0, g_total = 0;

#define EXPECT_EQ_INT(a, b, msg) do { \
    g_total++; \
    long _a = (long)(a), _b = (long)(b); \
    if (_a != _b) { fprintf(stderr, "  FAIL: %s: got %ld, expected %ld\n", (msg), _a, _b); g_fail++; } \
} while (0)

#define EXPECT_EQ_STR(a, b, msg) do { \
    g_total++; \
    if (!(a) || !(b) || strcmp((a), (b)) != 0) { \
        fprintf(stderr, "  FAIL: %s: got '%s' expected '%s'\n", (msg), (a)?(a):"(null)", (b)?(b):"(null)"); g_fail++; \
    } \
} while (0)

#define EXPECT_NOT_NULL(p, msg) do { \
    g_total++; \
    if (!(p)) { fprintf(stderr, "  FAIL: %s: NULL\n", (msg)); g_fail++; } \
} while (0)

static int count_descendants(const fo_node_t *n) {
    if (!n) return 0;
    int c = 1;
    for (const fo_node_t *k = n->first_child; k; k = k->next_sibling) c += count_descendants(k);
    return c;
}

static const fo_node_t *find_first(const fo_node_t *n, fo_node_type_t t) {
    if (!n) return NULL;
    if (n->type == t) return n;
    for (const fo_node_t *k = n->first_child; k; k = k->next_sibling) {
        const fo_node_t *r = find_first(k, t);
        if (r) return r;
    }
    return NULL;
}

static void test_helloworld(void) {
    fprintf(stderr, "test_helloworld\n");
    error_context_t ec; fop_error_init(&ec);
    fo_node_t *root = NULL;
    fop_status_t st = fo_tree_build_from_file("data/helloworld.fo", &root, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "build status");
    EXPECT_NOT_NULL(root, "root not null");
    if (root) {
        EXPECT_EQ_INT(root->type, FO_ROOT, "root type");
        const fo_node_t *block = find_first(root, FO_BLOCK);
        EXPECT_NOT_NULL(block, "block found");
        if (block && block->first_child && block->first_child->type == FO_TEXT_NODE) {
            EXPECT_EQ_STR(block->first_child->text, "Hello World!", "block text");
        }
    }
    fo_node_free_recursive(root);
}

static void test_descendant_count(void) {
    fprintf(stderr, "test_descendant_count\n");
    error_context_t ec; fop_error_init(&ec);
    fo_node_t *root = NULL;
    fop_status_t st = fo_tree_build_from_file("data/helloworld.fo", &root, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "build status");
    /* helloworld.fo: root, layout-master-set, simple-page-master, region-body,
     * page-sequence, flow, block, text-node = 8. */
    EXPECT_EQ_INT(count_descendants(root), 8, "descendant count");
    fo_node_free_recursive(root);
}

static void test_property_attribute_capture(void) {
    fprintf(stderr, "test_property_attribute_capture\n");
    error_context_t ec; fop_error_init(&ec);
    fo_node_t *root = NULL;
    fop_status_t st = fo_tree_build_from_file("data/helloworld.fo", &root, &ec);
    EXPECT_EQ_INT(st, FOP_OK, "build status");
    /* simple-page-master in helloworld.fo has master-name="simpleA4", page-height,
     * page-width, and four margin attributes. */
    const fo_node_t *spm = find_first(root, FO_SIMPLE_PAGE_MASTER);
    EXPECT_NOT_NULL(spm, "simple-page-master found");
    if (spm) {
        const char *name = fo_props_get_string(spm->props, PROP_MASTER_NAME);
        EXPECT_EQ_STR(name, "simpleA4", "master-name");
    }
    fo_node_free_recursive(root);
}

int main(void) {
    test_helloworld();
    test_descendant_count();
    test_property_attribute_capture();
    fprintf(stderr, "\n%d/%d tests passed\n", g_total - g_fail, g_total);
    return g_fail == 0 ? 0 : 1;
}
