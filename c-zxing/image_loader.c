#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "zxing.h"

LuminanceSource *image_load(const char *path) {
    int w, h, channels;
    uint8_t *data = stbi_load(path, &w, &h, &channels, 1); /* force grayscale */
    if (!data) return NULL;

    LuminanceSource *src = (LuminanceSource *)TRACKED_MALLOC(sizeof(LuminanceSource));
    if (!src) { stbi_image_free(data); return NULL; }

    /* Copy into tracked allocation so TRACKED_FREE works consistently */
    src->data = (uint8_t *)TRACKED_MALLOC((size_t)w * h);
    if (!src->data) { stbi_image_free(data); TRACKED_FREE(src); return NULL; }
    memcpy(src->data, data, (size_t)w * h);
    stbi_image_free(data);

    src->width = w;
    src->height = h;
    return src;
}

void image_free(LuminanceSource *src) {
    if (!src) return;
    TRACKED_FREE(src->data);
    TRACKED_FREE(src);
}
