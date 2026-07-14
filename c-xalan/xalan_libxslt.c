#include "xalan.h"

#ifdef HAVE_LIBXSLT
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <libxslt/xslt.h>
#include <libxslt/xsltutils.h>
#include <libxslt/transform.h>
#include <pthread.h>

struct LibxsltStylesheet {
    xsltStylesheetPtr ptr;
};

static pthread_once_t libxslt_init_once = PTHREAD_ONCE_INIT;

static void init_libxslt_once(void)
{
    xmlInitParser();
    xsltInit();
}

int xalan_libxslt_available(void)
{
    return 1;
}

LibxsltStylesheet *xalan_libxslt_load_stylesheet(const char *xsl_path)
{
    pthread_once(&libxslt_init_once, init_libxslt_once);

    xsltStylesheetPtr parsed =
        xsltParseStylesheetFile((const xmlChar *)xsl_path);
    if (!parsed) return NULL;
    if (parsed->encoding) xmlFree((xmlChar *)parsed->encoding);
    parsed->encoding = xmlStrdup((const xmlChar *)"UTF-8");

    LibxsltStylesheet *stylesheet = malloc(sizeof(*stylesheet));
    if (!stylesheet) {
        xsltFreeStylesheet(parsed);
        return NULL;
    }
    stylesheet->ptr = parsed;
    return stylesheet;
}

char *xalan_libxslt_transform_to_string(LibxsltStylesheet *stylesheet,
                                        const char *xml_path,
                                        int *out_len)
{
    if (out_len) *out_len = 0;
    if (!stylesheet || !stylesheet->ptr) return NULL;

    xmlDocPtr doc = xmlReadFile(xml_path, NULL, 0);
    if (!doc) return NULL;

    xmlDocPtr result = xsltApplyStylesheet(stylesheet->ptr, doc, NULL);
    if (!result) {
        xmlFreeDoc(doc);
        return NULL;
    }

    xmlChar *buffer = NULL;
    int len = 0;
    int rc = xsltSaveResultToString(&buffer, &len, result, stylesheet->ptr);

    char *out = NULL;
    if (rc >= 0 && buffer && len >= 0) {
        out = malloc((size_t)len + 1);
        if (out) {
            memcpy(out, buffer, (size_t)len);
            out[len] = '\0';
            if (out_len) *out_len = len;
        }
    }

    if (buffer) xmlFree(buffer);
    xmlFreeDoc(result);
    xmlFreeDoc(doc);
    return out;
}

void xalan_libxslt_free_stylesheet(LibxsltStylesheet *stylesheet)
{
    if (!stylesheet) return;
    if (stylesheet->ptr) xsltFreeStylesheet(stylesheet->ptr);
    free(stylesheet);
}

void xalan_libxslt_cleanup(void)
{
    xsltCleanupGlobals();
    xmlCleanupParser();
}

#else

struct LibxsltStylesheet {
    int unused;
};

int xalan_libxslt_available(void)
{
    return 0;
}

LibxsltStylesheet *xalan_libxslt_load_stylesheet(const char *xsl_path)
{
    (void)xsl_path;
    return NULL;
}

char *xalan_libxslt_transform_to_string(LibxsltStylesheet *stylesheet,
                                        const char *xml_path,
                                        int *out_len)
{
    (void)stylesheet;
    (void)xml_path;
    if (out_len) *out_len = 0;
    return NULL;
}

void xalan_libxslt_free_stylesheet(LibxsltStylesheet *stylesheet)
{
    (void)stylesheet;
}

void xalan_libxslt_cleanup(void)
{
}

#endif
