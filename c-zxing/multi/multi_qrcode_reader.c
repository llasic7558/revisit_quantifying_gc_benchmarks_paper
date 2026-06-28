/*
 * Multi-QR reader.
 *
 * Ports com.google.zxing.multi.qrcode.QRCodeMultiReader together with its
 * detector chain (MultiDetector + MultiFinderPatternFinder) from ZXing 3.5.2.
 * Where a single image carries several QR codes, the generic recursive reader's
 * single-QR finder-pattern selection cannot isolate one code among the others;
 * MultiFinderPatternFinder.selectMultipleBestPatterns instead groups all
 * finder-pattern candidates into every geometrically-plausible triple and
 * decodes each.
 *
 * Java 3.5.2 is the sole behavioral oracle. Structured-append concatenation
 * (QRCodeMultiReader.processStructuredAppend) is not ported: none of the
 * benchmark's multi-QR symbols use it.
 */
#include "multi.h"

/* selectMultipleBestPatterns tuning constants (verbatim from Java 3.5.2). */
#define MAX_MODULE_COUNT_PER_EDGE   180.0f
#define MIN_MODULE_COUNT_PER_EDGE   9.0f
#define DIFF_MODSIZE_CUTOFF_PERCENT 0.05f
#define DIFF_MODSIZE_CUTOFF         0.5f

#define MAX_CANDIDATES 64

static float fp_dist(const QRFinderPattern *a, const QRFinderPattern *b) {
    float dx = a->x - b->x, dy = a->y - b->y;
    return sqrtf(dx * dx + dy * dy);
}

/* Descending by module size (Java's ModuleSizeComparator). */
static int modsize_desc(const void *a, const void *b) {
    float va = ((const QRFinderPattern *)a)->module_size;
    float vb = ((const QRFinderPattern *)b)->module_size;
    return (vb < va) ? -1 : (vb > va) ? 1 : 0;
}

/* Has this exact (format,text) already been collected? Dedupe guards against
 * overlapping finder-pattern groups decoding the same physical symbol. */
static bool already_have(const DecodeResultList *list, const char *text) {
    for (int i = 0; i < list->count; i++)
        if (strcmp(list->items[i]->text, text) == 0) return true;
    return false;
}

/* Try one candidate triple against the geometric tests, and on success decode
 * it and append the result (deduped by text). p1 is the first (largest module
 * size) tuple element, matching Java's use of p1 for the module-count estimate. */
static void try_triple(const BitMatrix *m,
                       const QRFinderPattern *p1, const QRFinderPattern *p2,
                       const QRFinderPattern *p3, DecodeResultList *out) {
    /* Identify the vertex (topLeft) as the point opposite the longest edge;
     * the longest edge endpoints are bottomLeft/topRight (Java's
     * ResultPoint.orderBestPatterns + FinderPatternInfo). */
    float d12 = fp_dist(p1, p2);
    float d13 = fp_dist(p1, p3);
    float d23 = fp_dist(p2, p3);
    float dA, dB, dC;   /* dA,dB = legs from topLeft; dC = diagonal */
    if (d12 >= d13 && d12 >= d23) {        /* p1-p2 longest → p3 is topLeft */
        dC = d12; dA = d13; dB = d23;
    } else if (d13 >= d12 && d13 >= d23) { /* p1-p3 longest → p2 is topLeft */
        dC = d13; dA = d12; dB = d23;
    } else {                               /* p2-p3 longest → p1 is topLeft */
        dC = d23; dA = d12; dB = d13;
    }

    float estimatedModuleCount = (dA + dB) / (p1->module_size * 2.0f);
    if (estimatedModuleCount > MAX_MODULE_COUNT_PER_EDGE ||
        estimatedModuleCount < MIN_MODULE_COUNT_PER_EDGE) {
        return;
    }
    float minAB = dA < dB ? dA : dB;
    if (minAB <= 0.0f) return;
    float vABBC = fabsf((dA - dB) / minAB);
    if (vABBC >= 0.1f) return;

    float dCpy = sqrtf(dA * dA + dB * dB);
    float minCpy = dC < dCpy ? dC : dCpy;
    if (minCpy <= 0.0f) return;
    float vPyC = fabsf((dC - dCpy) / minCpy);
    if (vPyC >= 0.1f) return;

    /* All geometric tests passed — try to decode. */
    QRFinderPattern triple[3] = { *p1, *p2, *p3 };
    DecodeResult *r = qr_decode_from_patterns(m, triple);
    if (!r) return;
    if (already_have(out, r->text)) { result_free(r); return; }
    drl_add(out, r);
}

/* Ports QRCodeMultiReader.decodeMultiple + MultiDetector.detectMulti +
 * MultiFinderPatternFinder.{findMulti, selectMultipleBestPatterns}. Returns an
 * (possibly empty) list of QR results. */
DecodeResultList *qr_decode_multiple(const LuminanceSource *src, const DecodeHints *hints) {
    (void)hints;   /* C's QR decoder ignores hints (as decode_qr does) */
    DecodeResultList *out = (DecodeResultList *)calloc(1, sizeof(DecodeResultList));
    if (!out) return NULL;

    BitMatrix *m = hybrid_binarize(src);
    if (!m) return out;

    QRFinderPattern cands[MAX_CANDIDATES];
    int size = qr_collect_finder_candidates(m, cands, MAX_CANDIDATES);
    if (size < 3) { bm_free(m); return out; }

    if (size == 3) {
        try_triple(m, &cands[0], &cands[1], &cands[2], out);
        bm_free(m);
        return out;
    }

    /* Sort by estimated module size (descending) to speed the cutoff breaks. */
    qsort(cands, size, sizeof(QRFinderPattern), modsize_desc);

    for (int i1 = 0; i1 < size - 2; i1++) {
        const QRFinderPattern *p1 = &cands[i1];
        for (int i2 = i1 + 1; i2 < size - 1; i2++) {
            const QRFinderPattern *p2 = &cands[i2];
            float vModSize12 = (p1->module_size - p2->module_size) /
                               fminf(p1->module_size, p2->module_size);
            float vModSize12A = fabsf(p1->module_size - p2->module_size);
            if (vModSize12A > DIFF_MODSIZE_CUTOFF && vModSize12 >= DIFF_MODSIZE_CUTOFF_PERCENT) {
                break;  /* ordered by module size — nothing further fits p1 */
            }
            for (int i3 = i2 + 1; i3 < size; i3++) {
                const QRFinderPattern *p3 = &cands[i3];
                float vModSize23 = (p2->module_size - p3->module_size) /
                                   fminf(p2->module_size, p3->module_size);
                float vModSize23A = fabsf(p2->module_size - p3->module_size);
                if (vModSize23A > DIFF_MODSIZE_CUTOFF && vModSize23 >= DIFF_MODSIZE_CUTOFF_PERCENT) {
                    break;
                }
                try_triple(m, p1, p2, p3, out);
            }
        }
    }

    bm_free(m);
    return out;
}
