#include "xalan.h"
#include <assert.h>

static int tests_passed = 0;

static void test_xsl_parse(void)
{
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<html><xsl:apply-templates/></html>"
        "</xsl:template>"
        "<xsl:template match=\"title\">"
        "<h1><xsl:value-of select=\".\"/></h1>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);
    assert(ss != NULL);
    assert(ss->num_templates == 2);
    assert(strcmp(ss->templates[0].match, "/") == 0);
    assert(strcmp(ss->templates[1].match, "title") == 0);
    xsl_free(ss);
    printf("  PASS: test_xsl_parse\n");
    tests_passed++;
}

static void test_basic_transform(void)
{
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<html><body><xsl:apply-templates/></body></html>"
        "</xsl:template>"
        "<xsl:template match=\"greeting\">"
        "<p><xsl:value-of select=\".\"/></p>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse("<root><greeting>Hello World</greeting></root>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "<html>") != NULL);
    assert(strstr(html, "<body>") != NULL);
    assert(strstr(html, "<p>") != NULL);
    assert(strstr(html, "Hello World") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_basic_transform\n");
    tests_passed++;
}

static void test_xsl_if(void)
{
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:apply-templates/>"
        "</xsl:template>"
        "<xsl:template match=\"item\">"
        "<xsl:if test=\"@visible\">"
        "<p><xsl:value-of select=\".\"/></p>"
        "</xsl:if>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse(
        "<root>"
        "<item visible=\"yes\">shown</item>"
        "<item>hidden</item>"
        "</root>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "shown") != NULL);
    assert(strstr(html, "hidden") == NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_xsl_if\n");
    tests_passed++;
}

static void test_xsl_for_each(void)
{
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<ul>"
        "<xsl:for-each select=\"list/item\">"
        "<li><xsl:value-of select=\".\"/></li>"
        "</xsl:for-each>"
        "</ul>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse("<list><item>A</item><item>B</item><item>C</item></list>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "<ul>") != NULL);
    assert(strstr(html, "<li>A</li>") != NULL);
    assert(strstr(html, "<li>B</li>") != NULL);
    assert(strstr(html, "<li>C</li>") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_xsl_for_each\n");
    tests_passed++;
}

static void test_xsl_choose(void)
{
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:apply-templates/>"
        "</xsl:template>"
        "<xsl:template match=\"val\">"
        "<xsl:choose>"
        "<xsl:when test=\"@type='a'\">ALPHA</xsl:when>"
        "<xsl:when test=\"@type='b'\">BETA</xsl:when>"
        "<xsl:otherwise>OTHER</xsl:otherwise>"
        "</xsl:choose>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse("<root><val type=\"a\"/><val type=\"b\"/><val type=\"c\"/></root>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "ALPHA") != NULL);
    assert(strstr(html, "BETA") != NULL);
    assert(strstr(html, "OTHER") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_xsl_choose\n");
    tests_passed++;
}

static void test_xsl_attribute(void)
{
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:apply-templates/>"
        "</xsl:template>"
        "<xsl:template match=\"link\">"
        "<a><xsl:attribute name=\"href\"><xsl:value-of select=\"@url\"/></xsl:attribute>"
        "<xsl:value-of select=\".\"/></a>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse("<root><link url=\"http://example.com\">Click</link></root>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "<a") != NULL);
    assert(strstr(html, "href=\"http://example.com\"") != NULL);
    assert(strstr(html, "Click") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_xsl_attribute\n");
    tests_passed++;
}

static void test_id_lookup(void)
{
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:apply-templates select=\"root/ref\"/>"
        "</xsl:template>"
        "<xsl:template match=\"ref\">"
        "<p><xsl:value-of select=\"id(@target)\"/></p>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse(
        "<root>"
        "<item id=\"x1\">Found It</item>"
        "<ref target=\"x1\"/>"
        "</root>");
    IdIndex *ids = id_index_create();
    build_id_index(doc, ids);
    DOMNode *result = xsl_transform(doc, ss, ids);
    char *html = xml_serialize(result);

    assert(strstr(html, "Found It") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    id_index_free(ids);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_id_lookup\n");
    tests_passed++;
}

static void test_generate_id(void)
{
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:apply-templates select=\"root/item\"/>"
        "</xsl:template>"
        "<xsl:template match=\"item\">"
        "<a><xsl:attribute name=\"name\"><xsl:value-of select=\"generate-id(.)\"/></xsl:attribute>"
        "<xsl:value-of select=\".\"/></a>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse("<root><item>A</item><item>B</item></root>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    /* Each generate-id() should produce a name starting with N */
    assert(strstr(html, "name=\"N") != NULL);
    assert(strstr(html, "A") != NULL);
    assert(strstr(html, "B") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_generate_id\n");
    tests_passed++;
}

/* ── Variable/Parameter scoping tests ─────────────────────────────── */

static void test_xsl_variable(void)
{
    /* Test basic xsl:variable with select, referenced via $var in value-of */
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:variable name=\"greeting\" select=\"'Hello World'\"/>"
        "<p><xsl:value-of select=\"$greeting\"/></p>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse("<root/>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "<p>Hello World</p>") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_xsl_variable\n");
    tests_passed++;
}

static void test_xsl_variable_from_xpath(void)
{
    /* Test xsl:variable whose select is an XPath expression on the document */
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:variable name=\"title\" select=\"root/heading\"/>"
        "<h1><xsl:value-of select=\"$title\"/></h1>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse("<root><heading>My Title</heading></root>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "<h1>My Title</h1>") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_xsl_variable_from_xpath\n");
    tests_passed++;
}

static void test_xsl_call_template_with_param(void)
{
    /* Test xsl:call-template with xsl:with-param passing a value */
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:call-template name=\"greet\">"
        "<xsl:with-param name=\"who\" select=\"'Alice'\"/>"
        "</xsl:call-template>"
        "</xsl:template>"
        "<xsl:template name=\"greet\">"
        "<xsl:param name=\"who\" select=\"'World'\"/>"
        "<p>Hello <xsl:value-of select=\"$who\"/></p>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse("<root/>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "Hello Alice") != NULL);
    assert(strstr(html, "Hello World") == NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_xsl_call_template_with_param\n");
    tests_passed++;
}

static void test_xsl_param_default(void)
{
    /* Test that xsl:param uses its default when no with-param is provided */
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:call-template name=\"greet\"/>"
        "</xsl:template>"
        "<xsl:template name=\"greet\">"
        "<xsl:param name=\"who\" select=\"'Default'\"/>"
        "<p>Hello <xsl:value-of select=\"$who\"/></p>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse("<root/>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "Hello Default") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_xsl_param_default\n");
    tests_passed++;
}

static void test_xsl_variable_in_if(void)
{
    /* Test $variable used in xsl:if test condition */
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:variable name=\"flag\" select=\"'1'\"/>"
        "<xsl:if test=\"$flag='1'\">YES</xsl:if>"
        "<xsl:if test=\"$flag='0'\">NO</xsl:if>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse("<root/>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "YES") != NULL);
    assert(strstr(html, "NO") == NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_xsl_variable_in_if\n");
    tests_passed++;
}

static void test_xsl_multiple_with_params(void)
{
    /* Test call-template with multiple with-param children */
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:call-template name=\"format\">"
        "<xsl:with-param name=\"a\" select=\"'X'\"/>"
        "<xsl:with-param name=\"b\" select=\"'Y'\"/>"
        "</xsl:call-template>"
        "</xsl:template>"
        "<xsl:template name=\"format\">"
        "<xsl:param name=\"a\"/>"
        "<xsl:param name=\"b\"/>"
        "<p><xsl:value-of select=\"$a\"/>-<xsl:value-of select=\"$b\"/></p>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse("<root/>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "<p>X-Y</p>") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_xsl_multiple_with_params\n");
    tests_passed++;
}

static void test_var_scope_api(void)
{
    /* Direct API test for VarScope push/pop/set/get */
    VarScope *root = var_scope_push(NULL);
    var_scope_set(root, "x", "10");
    var_scope_set(root, "y", "20");

    assert(strcmp(var_scope_get_string(root, "x"), "10") == 0);
    assert(strcmp(var_scope_get_string(root, "y"), "20") == 0);
    assert(var_scope_get_string(root, "z") == NULL);

    /* Child scope inherits parent bindings */
    VarScope *child = var_scope_push(root);
    var_scope_set(child, "z", "30");
    assert(strcmp(var_scope_get_string(child, "x"), "10") == 0);
    assert(strcmp(var_scope_get_string(child, "z"), "30") == 0);

    /* Child scope can shadow parent */
    var_scope_set(child, "x", "99");
    assert(strcmp(var_scope_get_string(child, "x"), "99") == 0);
    /* Parent unchanged */
    assert(strcmp(var_scope_get_string(root, "x"), "10") == 0);

    var_scope_pop(child);
    var_scope_pop(root);
    printf("  PASS: test_var_scope_api\n");
    tests_passed++;
}

/* ── AVT (Attribute Value Template) tests ─────────────────────────── */

static void test_avt_simple(void)
{
    /* Test that {xpath} in literal element attributes is evaluated */
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:apply-templates select=\"root/item\"/>"
        "</xsl:template>"
        "<xsl:template match=\"item\">"
        "<a name=\"{@id}\"><xsl:value-of select=\".\"/></a>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse(
        "<root>"
        "<item id=\"x1\">First</item>"
        "<item id=\"x2\">Second</item>"
        "</root>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    /* The AVT {@ id} should resolve to the attribute value */
    assert(strstr(html, "name=\"x1\"") != NULL);
    assert(strstr(html, "name=\"x2\"") != NULL);
    assert(strstr(html, "First") != NULL);
    assert(strstr(html, "Second") != NULL);
    /* Should NOT have literal {@ id} in output */
    assert(strstr(html, "{@id}") == NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_avt_simple\n");
    tests_passed++;
}

static void test_avt_with_variable(void)
{
    /* Test AVT with $variable reference */
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:variable name=\"myid\" select=\"'note42'\"/>"
        "<a name=\"{$myid}\" href=\"#{$myid}\">link</a>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse("<root/>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "name=\"note42\"") != NULL);
    assert(strstr(html, "href=\"#note42\"") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_avt_with_variable\n");
    tests_passed++;
}

static void test_avt_no_braces(void)
{
    /* Test that attributes without {} are passed through literally */
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<div class=\"header\">text</div>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse("<root/>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "class=\"header\"") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_avt_no_braces\n");
    tests_passed++;
}

/* ── xsl:number tests ────────────────────────────────────────────── */

static void test_xsl_number_single(void)
{
    /* Test level="single" (default) number formatting */
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:apply-templates select=\"root/item\"/>"
        "</xsl:template>"
        "<xsl:template match=\"item\">"
        "<xsl:number format=\"1 \"/><xsl:value-of select=\".\"/>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse(
        "<root><item>A</item><item>B</item><item>C</item></root>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    /* Should produce "1 A2 B3 C" */
    assert(strstr(html, "1 ") != NULL);
    assert(strstr(html, "2 ") != NULL);
    assert(strstr(html, "3 ") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_xsl_number_single\n");
    tests_passed++;
}

static void test_xsl_number_alpha(void)
{
    /* Test alphabetic formatting: format="A " */
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:apply-templates select=\"root/item\"/>"
        "</xsl:template>"
        "<xsl:template match=\"item\">"
        "<xsl:number format=\"A \"/><xsl:value-of select=\".\"/>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse(
        "<root><item>X</item><item>Y</item><item>Z</item></root>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "A ") != NULL);
    assert(strstr(html, "B ") != NULL);
    assert(strstr(html, "C ") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_xsl_number_alpha\n");
    tests_passed++;
}

static void test_xsl_number_multiple(void)
{
    /* Test level="multiple" with hierarchical numbering */
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:apply-templates select=\"root/div1/div2\"/>"
        "</xsl:template>"
        "<xsl:template match=\"div2\">"
        "<xsl:number level=\"multiple\" count=\"div1 | div2\" format=\"1.1 \"/>"
        "<xsl:value-of select=\".\"/>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse(
        "<root>"
        "<div1><div2>A</div2><div2>B</div2></div1>"
        "<div1><div2>C</div2></div1>"
        "</root>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    /* Expected: "1.1 A1.2 B2.1 C" */
    assert(strstr(html, "1.1 ") != NULL);
    assert(strstr(html, "1.2 ") != NULL);
    assert(strstr(html, "2.1 ") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_xsl_number_multiple\n");
    tests_passed++;
}

static void test_xsl_number_bracketed(void)
{
    /* Test format="[1]" (prefix and suffix around number) */
    const char *xsl =
        "<xsl:transform xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\">"
        "<xsl:apply-templates select=\"root/note\"/>"
        "</xsl:template>"
        "<xsl:template match=\"note\">"
        "<xsl:number level=\"any\" format=\"[1]\"/>"
        "</xsl:template>"
        "</xsl:transform>";
    Stylesheet *ss = xsl_parse(xsl);

    DOMNode *doc = xml_parse(
        "<root><note>A</note><note>B</note><note>C</note></root>");
    DOMNode *result = xsl_transform(doc, ss, NULL);
    char *html = xml_serialize(result);

    assert(strstr(html, "[1]") != NULL);
    assert(strstr(html, "[2]") != NULL);
    assert(strstr(html, "[3]") != NULL);

    TRACKED_FREE(html);
    dom_free(result);
    dom_free(doc);
    xsl_free(ss);
    printf("  PASS: test_xsl_number_bracketed\n");
    tests_passed++;
}

/* ── Serialization tests ──────────────────────────────────────────── */

static void test_void_elements(void)
{
    /* Void elements like <br> and <img> should not have closing tags */
    DOMNode *doc = dom_create_node(NODE_DOCUMENT, "#document", NULL);
    DOMNode *div = dom_create_node(NODE_ELEMENT, "div", NULL);
    dom_append_child(doc, div);

    DOMNode *br = dom_create_node(NODE_ELEMENT, "br", NULL);
    dom_append_child(div, br);

    DOMNode *text = dom_create_node(NODE_TEXT, NULL, "hello");
    dom_append_child(div, text);

    DOMNode *hr = dom_create_node(NODE_ELEMENT, "hr", NULL);
    dom_append_child(div, hr);

    char *html = xml_serialize(doc);

    /* br and hr should NOT have closing tags or self-close with /> */
    assert(strstr(html, "<br>") != NULL);
    assert(strstr(html, "</br>") == NULL);
    assert(strstr(html, "<br/>") == NULL);
    assert(strstr(html, "<hr>") != NULL);
    assert(strstr(html, "</hr>") == NULL);

    TRACKED_FREE(html);
    dom_free(doc);
    printf("  PASS: test_void_elements\n");
    tests_passed++;
}

static void test_nonvoid_empty_elements(void)
{
    /* Non-void elements with no children should use explicit close tag */
    DOMNode *doc = dom_create_node(NODE_DOCUMENT, "#document", NULL);
    DOMNode *span = dom_create_node(NODE_ELEMENT, "span", NULL);
    dom_append_child(doc, span);

    char *html = xml_serialize(doc);

    assert(strstr(html, "<span></span>") != NULL);
    assert(strstr(html, "/>") == NULL);

    TRACKED_FREE(html);
    dom_free(doc);
    printf("  PASS: test_nonvoid_empty_elements\n");
    tests_passed++;
}

static void test_entity_encoding(void)
{
    /* Text content should escape &, < and > (matching Xalan-J) */
    DOMNode *doc = dom_create_node(NODE_DOCUMENT, "#document", NULL);
    DOMNode *p = dom_create_node(NODE_ELEMENT, "p", NULL);
    dom_append_child(doc, p);
    DOMNode *text = dom_create_node(NODE_TEXT, NULL, "a < b & c > d");
    dom_append_child(p, text);

    char *html = xml_serialize(doc);

    assert(strstr(html, "&lt;") != NULL);   /* < is escaped */
    assert(strstr(html, "&amp;") != NULL);  /* & is escaped */
    assert(strstr(html, "&gt;") != NULL);   /* > is escaped (matching Xalan-J) */

    TRACKED_FREE(html);
    dom_free(doc);
    printf("  PASS: test_entity_encoding\n");
    tests_passed++;
}

int main(void)
{
    printf("=== xsl tests ===\n");
    test_xsl_parse();
    test_basic_transform();
    test_xsl_if();
    test_xsl_for_each();
    test_xsl_choose();
    test_xsl_attribute();
    test_id_lookup();
    test_generate_id();

    /* Variable/parameter scoping tests */
    test_var_scope_api();
    test_xsl_variable();
    test_xsl_variable_from_xpath();
    test_xsl_call_template_with_param();
    test_xsl_param_default();
    test_xsl_variable_in_if();
    test_xsl_multiple_with_params();

    /* AVT tests */
    test_avt_simple();
    test_avt_with_variable();
    test_avt_no_braces();

    /* xsl:number tests */
    test_xsl_number_single();
    test_xsl_number_alpha();
    test_xsl_number_multiple();
    test_xsl_number_bracketed();

    /* Serialization tests */
    test_void_elements();
    test_nonvoid_empty_elements();
    test_entity_encoding();

    printf("=== %d tests passed ===\n", tests_passed);
    return 0;
}
