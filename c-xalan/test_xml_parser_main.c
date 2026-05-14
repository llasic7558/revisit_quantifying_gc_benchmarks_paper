#include "xalan.h"
#include <assert.h>

static int tests_passed = 0;

static void test_simple_element(void)
{
    DOMNode *doc = xml_parse("<root><child>hello</child></root>");
    assert(doc != NULL);
    assert(doc->type == NODE_DOCUMENT);
    DOMNode *root = doc->first_child;
    assert(root != NULL);
    assert(strcmp(root->name, "root") == 0);
    assert(root->num_children == 1);
    DOMNode *child = root->first_child;
    assert(strcmp(child->name, "child") == 0);
    assert(child->first_child->type == NODE_TEXT);
    assert(strcmp(child->first_child->value, "hello") == 0);
    dom_free(doc);
    printf("  PASS: test_simple_element\n");
    tests_passed++;
}

static void test_attributes(void)
{
    DOMNode *doc = xml_parse("<tag id=\"123\" class=\"foo\">text</tag>");
    DOMNode *root = doc->first_child;
    assert(strcmp(dom_get_attr(root, "id"), "123") == 0);
    assert(strcmp(dom_get_attr(root, "class"), "foo") == 0);
    assert(dom_get_attr(root, "missing") == NULL);
    dom_free(doc);
    printf("  PASS: test_attributes\n");
    tests_passed++;
}

static void test_self_closing(void)
{
    DOMNode *doc = xml_parse("<root><br/><hr /></root>");
    DOMNode *root = doc->first_child;
    assert(root->num_children == 2);
    assert(strcmp(root->first_child->name, "br") == 0);
    assert(root->first_child->num_children == 0);
    dom_free(doc);
    printf("  PASS: test_self_closing\n");
    tests_passed++;
}

static void test_entities(void)
{
    DOMNode *doc = xml_parse("<p>a &amp; b &lt; c</p>");
    char *text = dom_text_content(doc->first_child);
    assert(strcmp(text, "a & b < c") == 0);
    TRACKED_FREE(text);
    dom_free(doc);
    printf("  PASS: test_entities\n");
    tests_passed++;
}

static void test_xml_declaration(void)
{
    DOMNode *doc = xml_parse("<?xml version=\"1.0\"?>\n<root>ok</root>");
    assert(doc->first_child != NULL);
    assert(strcmp(doc->first_child->name, "root") == 0);
    dom_free(doc);
    printf("  PASS: test_xml_declaration\n");
    tests_passed++;
}

static void test_comments(void)
{
    DOMNode *doc = xml_parse("<root><!-- comment -->text</root>");
    char *text = dom_text_content(doc->first_child);
    assert(strcmp(text, "text") == 0);
    TRACKED_FREE(text);
    dom_free(doc);
    printf("  PASS: test_comments\n");
    tests_passed++;
}

static void test_nested(void)
{
    DOMNode *doc = xml_parse("<a><b><c>deep</c></b><d/></a>");
    DOMNode *a = doc->first_child;
    assert(a->num_children == 2);
    DOMNode *b = a->first_child;
    assert(strcmp(b->name, "b") == 0);
    DOMNode *c = b->first_child;
    assert(strcmp(c->name, "c") == 0);
    char *text = dom_text_content(c);
    assert(strcmp(text, "deep") == 0);
    TRACKED_FREE(text);
    dom_free(doc);
    printf("  PASS: test_nested\n");
    tests_passed++;
}

static void test_dom_text_content(void)
{
    DOMNode *doc = xml_parse("<p>hello <b>world</b> end</p>");
    char *text = dom_text_content(doc->first_child);
    assert(strstr(text, "hello") != NULL);
    assert(strstr(text, "world") != NULL);
    assert(strstr(text, "end") != NULL);
    TRACKED_FREE(text);
    dom_free(doc);
    printf("  PASS: test_dom_text_content\n");
    tests_passed++;
}

int main(void)
{
    printf("=== xml_parser.c tests ===\n");
    test_simple_element();
    test_attributes();
    test_self_closing();
    test_entities();
    test_xml_declaration();
    test_comments();
    test_nested();
    test_dom_text_content();
    printf("=== %d tests passed ===\n", tests_passed);
    return 0;
}
