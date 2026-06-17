#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "zxing.h"

/*
 * Mirror Java's com.google.zxing.client.j2se.BufferedImageLuminanceSource as
 * closely as stb_image allows:
 *   1. Fully-transparent pixels (alpha == 0) are forced to white, matching
 *      BufferedImageLuminanceSource's constructor.
 *   2. RGB -> gray uses rounded ITU-R luma (0.299R + 0.587G + 0.114B), which
 *      reproduces Java's TYPE_BYTE_GRAY conversion to within +/-1 (Java2D's ICC
 *      sRGB->CS_GRAY transform differs only at a sub-LSB level on ~0.03% of
 *      pixels; exact byte parity is not achievable without porting the ICC
 *      lookup). stb's default channel-reduction truncates instead of rounding,
 *      which diverges from Java on ~47% of pixels, so we do the math here.
 * Fixed-point coefficients: round(c * 65536) = 19595 / 38470 / 7471.
 */
LuminanceSource *image_load(const char *path) {
    int w, h, channels;
    /* Request RGBA so we can honour the alpha==0 -> white rule. */
    uint8_t *px = stbi_load(path, &w, &h, &channels, 4);
    if (!px) return NULL;

    LuminanceSource *src = (LuminanceSource *)TRACKED_MALLOC(sizeof(LuminanceSource));
    if (!src) { stbi_image_free(px); return NULL; }

    src->data = (uint8_t *)TRACKED_MALLOC((size_t)w * h);
    if (!src->data) { stbi_image_free(px); TRACKED_FREE(src); return NULL; }

    for (int i = 0; i < w * h; i++) {
        int r = px[4 * i], g = px[4 * i + 1], b = px[4 * i + 2], a = px[4 * i + 3];
        if (a == 0) { r = g = b = 0xFF; }   /* transparent -> white */
        int gray = (r * 19595 + g * 38470 + b * 7471 + 32768) >> 16;
        src->data[i] = (uint8_t)(gray > 255 ? 255 : gray);
    }
    stbi_image_free(px);

    src->width = w;
    src->height = h;
    return src;
}

void image_free(LuminanceSource *src) {
    if (!src) return;
    TRACKED_FREE(src->data);
    TRACKED_FREE(src);
}
