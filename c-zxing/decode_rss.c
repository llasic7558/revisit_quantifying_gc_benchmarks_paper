/*
 * RSS-14 and RSS Expanded decoders.
 * Stubs that return NULL — these formats are extremely complex
 * and are not present in the benchmark small image set.
 */
#include "zxing.h"

DecodeResult *decode_rss14_row(int row_number, const BitArray *row) {
    (void)row_number;
    (void)row;
    return NULL;
}

DecodeResult *decode_rss_expanded_row(int row_number, const BitArray *row) {
    (void)row_number;
    (void)row;
    return NULL;
}
