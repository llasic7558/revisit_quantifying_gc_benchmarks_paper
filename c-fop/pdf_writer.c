/* pdf_writer.c — minimal PDF 1.4 writer (Phase 1).
 *
 * Produces a deterministic, uncompressed (when compress=false) PDF file
 * with a single Helvetica-text page using Base14 font references.
 * Phase 4+ adds image XObjects, font embedding, and multi-page support.
 */

#include "pdf_writer.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <stdarg.h>

/* ---- Internal types ---- */

typedef struct page_record {
    char  *content_stream;   /* the page's content stream as raw bytes */
    size_t content_len;
    char  *base_font;        /* PostScript font name, e.g. "Helvetica" */
    int32_t width_mpt, height_mpt;
    struct page_record *next;
} page_record_t;

struct pdf_doc {
    page_record_t *pages_head;
    page_record_t *pages_tail;
    size_t         n_pages;
};

/* ---- Doc lifecycle ---- */

pdf_doc_t *pdf_doc_new(void) {
    pdf_doc_t *d = STAGE_CALLOC(FOP_STAGE_RENDER, 1, sizeof(*d));
    return d;
}

void pdf_doc_free(pdf_doc_t *d) {
    if (!d) return;
    page_record_t *p = d->pages_head;
    while (p) {
        page_record_t *n = p->next;
        TRACKED_FREE(p->content_stream);
        TRACKED_FREE(p->base_font);
        TRACKED_FREE(p);
        p = n;
    }
    TRACKED_FREE(d);
}

/* ---- Content stream construction ---- */

static int append_bytes(char **buf, size_t *len, size_t *cap, const char *src, size_t n) {
    if (*len + n + 1 > *cap) {
        size_t nc = (*cap ? *cap : 256);
        while (nc < *len + n + 1) nc *= 2;
        char *nb = TRACKED_REALLOC(*buf, nc);
        if (!nb) return -1;
        *buf = nb;
        *cap = nc;
    }
    memcpy(*buf + *len, src, n);
    *len += n;
    (*buf)[*len] = '\0';
    return 0;
}

static int append_str(char **buf, size_t *len, size_t *cap, const char *s) {
    return append_bytes(buf, len, cap, s, strlen(s));
}

static int append_fmt(char **buf, size_t *len, size_t *cap, const char *fmt, ...) {
    char tmp[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n < 0) return -1;
    /* vsnprintf returns the length it WOULD have written on truncation.
     * Clamp to the actual buffer size so append_bytes doesn't read past tmp. */
    if ((size_t)n >= sizeof(tmp)) n = (int)sizeof(tmp) - 1;
    return append_bytes(buf, len, cap, tmp, (size_t)n);
}

/* PDF string escape: ( and ) and \ need escaping. */
static void escape_pdf_string(const char *src, size_t src_len, char **out, size_t *out_len, size_t *out_cap) {
    for (size_t i = 0; i < src_len; i++) {
        char c = src[i];
        if (c == '(' || c == ')' || c == '\\') {
            char esc[2] = {'\\', c};
            append_bytes(out, out_len, out_cap, esc, 2);
        } else {
            append_bytes(out, out_len, out_cap, &c, 1);
        }
    }
}

/* Walk the area tree under a page. For each AREA_TEXT, emit BT/ET text-show
 * operators positioned in PDF user-space. */
static int build_content_stream(const area_t *page, char **out, size_t *out_len, const char **base_font_out) {
    size_t cap = 0;
    *base_font_out = "Helvetica";

    /* Iterate region → blocks → lines → text. */
    for (const area_t *region = page->first_child; region; region = region->next_sibling) {
        if (region->type != AREA_REGION) continue;
        for (const area_t *block = region->first_child; block; block = block->next_sibling) {
            if (block->type != AREA_BLOCK) continue;
            for (const area_t *line = block->first_child; line; line = line->next_sibling) {
                if (line->type != AREA_LINE) continue;
                for (const area_t *txt = line->first_child; txt; txt = txt->next_sibling) {
                    if (txt->type != AREA_TEXT || !txt->text) continue;

                    /* Convert millipoints to PDF points (1pt = 1000 millipoints).
                     * PDF user-space y-origin is the bottom of the page, so flip:
                     *   pdf_y = page_h - region_y - block_y - line_y - text_y - font_size */
                    double font_pt = (double)txt->font_size_mpt / 1000.0;
                    double pdf_x = ((double)(region->x + block->x + line->x + txt->x)) / 1000.0;
                    double pdf_y = ((double)(page->h - region->y - block->y - line->y - txt->y - txt->font_size_mpt)) / 1000.0;

                    if (append_str(out, out_len, &cap, "BT\n") < 0) return -1;
                    if (append_fmt(out, out_len, &cap, "/F1 %.4f Tf\n", font_pt) < 0) return -1;
                    if (append_fmt(out, out_len, &cap, "%.4f %.4f Td\n", pdf_x, pdf_y) < 0) return -1;
                    if (append_str(out, out_len, &cap, "(") < 0) return -1;
                    {
                        size_t esc_cap = cap;
                        escape_pdf_string(txt->text, txt->text_len, out, out_len, &esc_cap);
                        cap = esc_cap;
                    }
                    if (append_str(out, out_len, &cap, ") Tj\n") < 0) return -1;
                    if (append_str(out, out_len, &cap, "ET\n") < 0) return -1;
                }
            }
        }
    }
    return 0;
}

fop_status_t pdf_doc_add_page(pdf_doc_t *d, const area_t *page_area, error_context_t *ec) {
    if (!d || !page_area) {
        fop_set_error(ec, FOP_ERR_PDF_INTERNAL, "pdf_render", 0, 0, "null arg");
        return FOP_ERR_PDF_INTERNAL;
    }
    page_record_t *p = STAGE_CALLOC(FOP_STAGE_RENDER, 1, sizeof(*p));
    if (!p) return FOP_ERR_OOM;
    p->width_mpt = page_area->w;
    p->height_mpt = page_area->h;

    char  *content = NULL;
    size_t content_len = 0;
    const char *base_font = NULL;
    if (build_content_stream(page_area, &content, &content_len, &base_font) < 0) {
        TRACKED_FREE(content);
        TRACKED_FREE(p);
        return FOP_ERR_PDF_INTERNAL;
    }
    p->content_stream = content;
    p->content_len = content_len;
    p->base_font = TRACKED_STRDUP(base_font ? base_font : "Helvetica");

    if (d->pages_tail) {
        d->pages_tail->next = p;
        d->pages_tail = p;
    } else {
        d->pages_head = d->pages_tail = p;
    }
    d->n_pages++;
    return FOP_OK;
}

/* ---- Output serialization ---- */

typedef struct {
    long  *xref;     /* offset of object N */
    size_t n_obj;
    size_t cap;
} xref_t;

static int xref_set(xref_t *x, size_t obj_num, long off) {
    if (obj_num >= x->cap) {
        size_t nc = x->cap ? x->cap * 2 : 16;
        while (nc <= obj_num) nc *= 2;
        long *nx = TRACKED_REALLOC(x->xref, nc * sizeof(*nx));
        if (!nx) return -1;
        for (size_t i = x->cap; i < nc; i++) nx[i] = 0;
        x->xref = nx;
        x->cap = nc;
    }
    x->xref[obj_num] = off;
    if (obj_num >= x->n_obj) x->n_obj = obj_num + 1;
    return 0;
}

fop_status_t pdf_doc_write_file(const pdf_doc_t *d, const char *path, bool compress, error_context_t *ec) {
    (void)compress; /* Phase 1: always uncompressed */

    FILE *f = fopen(path, "wb");
    if (!f) { fop_set_error(ec, FOP_ERR_IO, "pdf_write", 0, 0, "fopen %s: %s", path, strerror(errno)); return FOP_ERR_IO; }

    xref_t x = {0};

    /* Object numbering plan:
     *   1 = Catalog
     *   2 = Pages tree
     *   3 = Font (Helvetica)
     *   4 = Page 1
     *   5 = Page 1 content stream
     *   6 = Page 2 (if any)
     *   7 = Page 2 content stream
     *   ...
     */

    /* Header */
    fputs("%PDF-1.4\n%\xe2\xe3\xcf\xd3\n", f);

    /* 1: Catalog */
    long off1 = ftell(f);
    xref_set(&x, 1, off1);
    fputs("1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n", f);

    /* 2: Pages tree */
    long off2 = ftell(f);
    xref_set(&x, 2, off2);
    fprintf(f, "2 0 obj\n<< /Type /Pages /Count %zu /Kids [", d->n_pages);
    for (size_t i = 0; i < d->n_pages; i++) {
        fprintf(f, " %zu 0 R", 4 + 2 * i);
    }
    fputs(" ] >>\nendobj\n", f);

    /* 3: Helvetica font */
    long off3 = ftell(f);
    xref_set(&x, 3, off3);
    fputs("3 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>\nendobj\n", f);

    /* Pages and content streams */
    size_t i = 0;
    for (const page_record_t *p = d->pages_head; p; p = p->next, i++) {
        size_t page_obj    = 4 + 2 * i;
        size_t content_obj = 5 + 2 * i;

        /* Page object */
        long off_p = ftell(f);
        xref_set(&x, page_obj, off_p);
        double pw = (double)p->width_mpt / 1000.0;
        double ph = (double)p->height_mpt / 1000.0;
        fprintf(f,
            "%zu 0 obj\n"
            "<< /Type /Page /Parent 2 0 R "
            "/MediaBox [0 0 %.4f %.4f] "
            "/Resources << /Font << /F1 3 0 R >> >> "
            "/Contents %zu 0 R >>\n"
            "endobj\n",
            page_obj, pw, ph, content_obj);

        /* Content stream */
        long off_c = ftell(f);
        xref_set(&x, content_obj, off_c);
        fprintf(f, "%zu 0 obj\n<< /Length %zu >>\nstream\n", content_obj, p->content_len);
        fwrite(p->content_stream, 1, p->content_len, f);
        fputs("\nendstream\nendobj\n", f);
    }

    /* xref table */
    long xref_off = ftell(f);
    fprintf(f, "xref\n0 %zu\n", x.n_obj);
    fputs("0000000000 65535 f \n", f);
    for (size_t k = 1; k < x.n_obj; k++) {
        fprintf(f, "%010ld 00000 n \n", x.xref[k]);
    }

    /* Trailer */
    fprintf(f, "trailer\n<< /Size %zu /Root 1 0 R >>\nstartxref\n%ld\n%%%%EOF\n", x.n_obj, xref_off);

    TRACKED_FREE(x.xref);
    fclose(f);
    return FOP_OK;
}
