#ifndef CFOP_PDF_WRITER_H
#define CFOP_PDF_WRITER_H

#include "fop.h"
#include "layout_block.h"
#include "fonts_afm.h"

typedef struct pdf_doc pdf_doc_t;

/* Construct a new empty PDF document. */
pdf_doc_t *pdf_doc_new(void);

/* Free a PDF document. */
void pdf_doc_free(pdf_doc_t *d);

/* Add a single page from a laid-out PageArea. Phase 1 ignores anything
 * beyond AREA_BLOCK > AREA_LINE > AREA_TEXT. */
fop_status_t pdf_doc_add_page(pdf_doc_t *d, const area_t *page_area, error_context_t *ec);

/* Serialize the document to a file. Determinism: object IDs assigned in
 * insertion order, %.4f for reals, no /CreationDate, optionally
 * uncompressed (compress=false) for golden diffing. */
fop_status_t pdf_doc_write_file(const pdf_doc_t *d, const char *path, bool compress, error_context_t *ec);

#endif /* CFOP_PDF_WRITER_H */
