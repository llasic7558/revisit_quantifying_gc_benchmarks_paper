#ifndef ZXING_MULTI_H
#define ZXING_MULTI_H

#include "../zxing.h"

/*
 * Multi-barcode reader. Ports com.google.zxing.multi.GenericMultipleBarcodeReader
 * (ZXing 3.5.2), wrapping the single-result MultiFormatReader (multi_format_decode)
 * as its delegate. See multi/multi_barcode_reader.c.
 *
 * Crops a sub-rectangle of a LuminanceSource (mirrors BinaryBitmap.crop, which
 * crops the underlying LuminanceSource and re-binarizes). Caller frees the
 * returned source with image_free(). Returns NULL on an empty/invalid region.
 */
LuminanceSource *luminance_crop(const LuminanceSource *src,
                                int left, int top, int width, int height);

/*
 * Multi-QR reader. Ports com.google.zxing.multi.qrcode.QRCodeMultiReader
 * (+ MultiDetector / MultiFinderPatternFinder). Returns an (possibly empty)
 * list of every QR code detected via finder-pattern grouping. Caller frees with
 * decode_result_list_free(). See multi/multi_qrcode_reader.c.
 */
DecodeResultList *qr_decode_multiple(const LuminanceSource *src, const DecodeHints *hints);

#endif /* ZXING_MULTI_H */
