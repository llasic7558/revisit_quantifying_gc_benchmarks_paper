/*
 * aztec_detector.c -- Aztec Code detector.
 *
 * Faithful port of ZXing 3.5.2:
 *   com.google.zxing.aztec.detector.Detector
 *   com.google.zxing.common.detector.WhiteRectangleDetector
 *   com.google.zxing.common.detector.MathUtils
 *   com.google.zxing.common.{DefaultGridSampler, GridSampler, PerspectiveTransform}
 *
 * Finds the central bull's-eye, reads the mode-message ring (RS-corrected
 * over GF(2^4)), derives compact/full + layer + datablock counts, and
 * samples the oriented data grid into a BitMatrix. Outcome-only: corner
 * ResultPoints are not retained.
 */
#include "aztec.h"
#include <math.h>

/* ================================================================== */
/*  MathUtils                                                          */
/* ================================================================== */

static int mu_round(float d) {
    return (int)(d + (d < 0.0f ? -0.5f : 0.5f));
}

static float mu_distance_i(int aX, int aY, int bX, int bY) {
    double xDiff = aX - bX;
    double yDiff = aY - bY;
    return (float)sqrt(xDiff * xDiff + yDiff * yDiff);
}

static float mu_distance_f(float aX, float aY, float bX, float bY) {
    double xDiff = aX - bX;
    double yDiff = aY - bY;
    return (float)sqrt(xDiff * xDiff + yDiff * yDiff);
}

/* ================================================================== */
/*  Geometry primitives                                               */
/* ================================================================== */

typedef struct { int x, y; } PointI;
typedef struct { float x, y; } PointF;

/* ================================================================== */
/*  PerspectiveTransform (Wolberg 3.4.2)                              */
/* ================================================================== */

typedef struct {
    float a11, a12, a13, a21, a22, a23, a31, a32, a33;
} PTransform;

static PTransform pt_make(float a11, float a21, float a31,
                          float a12, float a22, float a32,
                          float a13, float a23, float a33) {
    PTransform t = { a11, a12, a13, a21, a22, a23, a31, a32, a33 };
    return t;
}

static PTransform pt_square_to_quad(float x0, float y0, float x1, float y1,
                                    float x2, float y2, float x3, float y3) {
    float dx3 = x0 - x1 + x2 - x3;
    float dy3 = y0 - y1 + y2 - y3;
    if (dx3 == 0.0f && dy3 == 0.0f) {
        return pt_make(x1 - x0, x2 - x1, x0,
                       y1 - y0, y2 - y1, y0,
                       0.0f, 0.0f, 1.0f);
    } else {
        float dx1 = x1 - x2;
        float dx2 = x3 - x2;
        float dy1 = y1 - y2;
        float dy2 = y3 - y2;
        float denominator = dx1 * dy2 - dx2 * dy1;
        float a13 = (dx3 * dy2 - dx2 * dy3) / denominator;
        float a23 = (dx1 * dy3 - dx3 * dy1) / denominator;
        return pt_make(x1 - x0 + a13 * x1, x3 - x0 + a23 * x3, x0,
                       y1 - y0 + a13 * y1, y3 - y0 + a23 * y3, y0,
                       a13, a23, 1.0f);
    }
}

static PTransform pt_build_adjoint(const PTransform *t) {
    return pt_make(t->a22 * t->a33 - t->a23 * t->a32,
                   t->a23 * t->a31 - t->a21 * t->a33,
                   t->a21 * t->a32 - t->a22 * t->a31,
                   t->a13 * t->a32 - t->a12 * t->a33,
                   t->a11 * t->a33 - t->a13 * t->a31,
                   t->a12 * t->a31 - t->a11 * t->a32,
                   t->a12 * t->a23 - t->a13 * t->a22,
                   t->a13 * t->a21 - t->a11 * t->a23,
                   t->a11 * t->a22 - t->a12 * t->a21);
}

static PTransform pt_quad_to_square(float x0, float y0, float x1, float y1,
                                    float x2, float y2, float x3, float y3) {
    PTransform s2q = pt_square_to_quad(x0, y0, x1, y1, x2, y2, x3, y3);
    return pt_build_adjoint(&s2q);
}

static PTransform pt_times(const PTransform *t, const PTransform *o) {
    return pt_make(t->a11 * o->a11 + t->a21 * o->a12 + t->a31 * o->a13,
                   t->a11 * o->a21 + t->a21 * o->a22 + t->a31 * o->a23,
                   t->a11 * o->a31 + t->a21 * o->a32 + t->a31 * o->a33,
                   t->a12 * o->a11 + t->a22 * o->a12 + t->a32 * o->a13,
                   t->a12 * o->a21 + t->a22 * o->a22 + t->a32 * o->a23,
                   t->a12 * o->a31 + t->a22 * o->a32 + t->a32 * o->a33,
                   t->a13 * o->a11 + t->a23 * o->a12 + t->a33 * o->a13,
                   t->a13 * o->a21 + t->a23 * o->a22 + t->a33 * o->a23,
                   t->a13 * o->a31 + t->a23 * o->a32 + t->a33 * o->a33);
}

static PTransform pt_quad_to_quad(float x0, float y0, float x1, float y1,
                                  float x2, float y2, float x3, float y3,
                                  float x0p, float y0p, float x1p, float y1p,
                                  float x2p, float y2p, float x3p, float y3p) {
    PTransform qToS = pt_quad_to_square(x0, y0, x1, y1, x2, y2, x3, y3);
    PTransform sToQ = pt_square_to_quad(x0p, y0p, x1p, y1p, x2p, y2p, x3p, y3p);
    return pt_times(&sToQ, &qToS);
}

static void pt_transform_points(const PTransform *t, float *points, int len) {
    int maxI = len - 1;
    for (int i = 0; i < maxI; i += 2) {
        float x = points[i];
        float y = points[i + 1];
        float denominator = t->a13 * x + t->a23 * y + t->a33;
        points[i] = (t->a11 * x + t->a21 * y + t->a31) / denominator;
        points[i + 1] = (t->a12 * x + t->a22 * y + t->a32) / denominator;
    }
}

/* GridSampler.checkAndNudgePoints — returns false (NotFound) if a point
 * lies more than 1px off the image; nudges barely-off endpoints. */
static bool check_and_nudge_points(const BitMatrix *image, float *points, int len) {
    int width = image->width;
    int height = image->height;
    bool nudged = true;
    int maxOffset = len - 1;
    for (int offset = 0; offset < maxOffset && nudged; offset += 2) {
        int x = (int)points[offset];
        int y = (int)points[offset + 1];
        if (x < -1 || x > width || y < -1 || y > height) return false;
        nudged = false;
        if (x == -1) { points[offset] = 0.0f; nudged = true; }
        else if (x == width) { points[offset] = (float)(width - 1); nudged = true; }
        if (y == -1) { points[offset + 1] = 0.0f; nudged = true; }
        else if (y == height) { points[offset + 1] = (float)(height - 1); nudged = true; }
    }
    nudged = true;
    for (int offset = len - 2; offset >= 0 && nudged; offset -= 2) {
        int x = (int)points[offset];
        int y = (int)points[offset + 1];
        if (x < -1 || x > width || y < -1 || y > height) return false;
        nudged = false;
        if (x == -1) { points[offset] = 0.0f; nudged = true; }
        else if (x == width) { points[offset] = (float)(width - 1); nudged = true; }
        if (y == -1) { points[offset + 1] = 0.0f; nudged = true; }
        else if (y == height) { points[offset + 1] = (float)(height - 1); nudged = true; }
    }
    return true;
}

/* DefaultGridSampler.sampleGrid. Returns NULL on NotFound. */
static BitMatrix *grid_sample(const BitMatrix *image, int dimension,
                              const PTransform *transform) {
    if (dimension <= 0) return NULL;
    BitMatrix *bits = bm_create(dimension, dimension);
    if (!bits) return NULL;
    int len = 2 * dimension;
    float *points = (float *)malloc((size_t)len * sizeof(float));
    if (!points) { bm_free(bits); return NULL; }

    int width = image->width, height = image->height;
    for (int y = 0; y < dimension; y++) {
        float iValue = y + 0.5f;
        for (int x = 0; x < len; x += 2) {
            points[x] = (float)(x / 2) + 0.5f;
            points[x + 1] = iValue;
        }
        pt_transform_points(transform, points, len);
        if (!check_and_nudge_points(image, points, len)) {
            free(points); bm_free(bits); return NULL;
        }
        for (int x = 0; x < len; x += 2) {
            int px = (int)points[x];
            int py = (int)points[x + 1];
            /* Java relies on BitMatrix.get throwing AIOOBE here, caught and
             * converted to NotFound. Replicate by bailing on any OOB point. */
            if (px < 0 || px >= width || py < 0 || py >= height) {
                free(points); bm_free(bits); return NULL;
            }
            if (bm_get(image, px, py))
                bm_set(bits, x / 2, y);
        }
    }
    free(points);
    return bits;
}

/* ================================================================== */
/*  WhiteRectangleDetector                                            */
/* ================================================================== */

#define WRD_INIT_SIZE 10
#define WRD_CORR 1

static bool wrd_contains_black_point(const BitMatrix *image, int a, int b,
                                     int fixed, bool horizontal) {
    if (horizontal) {
        for (int x = a; x <= b; x++)
            if (bm_get(image, x, fixed)) return true;
    } else {
        for (int y = a; y <= b; y++)
            if (bm_get(image, fixed, y)) return true;
    }
    return false;
}

/* Returns true and writes the black point if found on the segment. */
static bool wrd_black_on_segment(const BitMatrix *image, float aX, float aY,
                                 float bX, float bY, PointF *out) {
    int dist = mu_round(mu_distance_f(aX, aY, bX, bY));
    if (dist == 0) return false;
    float xStep = (bX - aX) / dist;
    float yStep = (bY - aY) / dist;
    for (int i = 0; i < dist; i++) {
        int x = mu_round(aX + i * xStep);
        int y = mu_round(aY + i * yStep);
        if (bm_get(image, x, y)) { out->x = (float)x; out->y = (float)y; return true; }
    }
    return false;
}

static void wrd_center_edges(const BitMatrix *image, PointF y, PointF z,
                             PointF x, PointF t, PointF out[4]) {
    float yi = y.x, yj = y.y;
    float zi = z.x, zj = z.y;
    float xi = x.x, xj = x.y;
    float ti = t.x, tj = t.y;
    if (yi < image->width / 2.0f) {
        out[0] = (PointF){ ti - WRD_CORR, tj + WRD_CORR };
        out[1] = (PointF){ zi + WRD_CORR, zj + WRD_CORR };
        out[2] = (PointF){ xi - WRD_CORR, xj - WRD_CORR };
        out[3] = (PointF){ yi + WRD_CORR, yj - WRD_CORR };
    } else {
        out[0] = (PointF){ ti + WRD_CORR, tj + WRD_CORR };
        out[1] = (PointF){ zi + WRD_CORR, zj - WRD_CORR };
        out[2] = (PointF){ xi - WRD_CORR, xj + WRD_CORR };
        out[3] = (PointF){ yi - WRD_CORR, yj - WRD_CORR };
    }
}

/* WhiteRectangleDetector(image, initSize, x, y).detect().
 * Returns false on NotFound (including constructor's too-small check). */
static bool white_rect_detect(const BitMatrix *image, int initSize,
                              int cx, int cy, PointF out[4]) {
    int height = image->height;
    int width = image->width;
    int halfsize = initSize / 2;
    int leftInit = cx - halfsize;
    int rightInit = cx + halfsize;
    int upInit = cy - halfsize;
    int downInit = cy + halfsize;
    if (upInit < 0 || leftInit < 0 || downInit >= height || rightInit >= width)
        return false;

    int left = leftInit, right = rightInit, up = upInit, down = downInit;
    bool sizeExceeded = false;
    bool aBlackPointFoundOnBorder = true;
    bool atRight = false, atBottom = false, atLeft = false, atTop = false;

    while (aBlackPointFoundOnBorder) {
        aBlackPointFoundOnBorder = false;

        bool rightBorderNotWhite = true;
        while ((rightBorderNotWhite || !atRight) && right < width) {
            rightBorderNotWhite = wrd_contains_black_point(image, up, down, right, false);
            if (rightBorderNotWhite) { right++; aBlackPointFoundOnBorder = true; atRight = true; }
            else if (!atRight) { right++; }
        }
        if (right >= width) { sizeExceeded = true; break; }

        bool bottomBorderNotWhite = true;
        while ((bottomBorderNotWhite || !atBottom) && down < height) {
            bottomBorderNotWhite = wrd_contains_black_point(image, left, right, down, true);
            if (bottomBorderNotWhite) { down++; aBlackPointFoundOnBorder = true; atBottom = true; }
            else if (!atBottom) { down++; }
        }
        if (down >= height) { sizeExceeded = true; break; }

        bool leftBorderNotWhite = true;
        while ((leftBorderNotWhite || !atLeft) && left >= 0) {
            leftBorderNotWhite = wrd_contains_black_point(image, up, down, left, false);
            if (leftBorderNotWhite) { left--; aBlackPointFoundOnBorder = true; atLeft = true; }
            else if (!atLeft) { left--; }
        }
        if (left < 0) { sizeExceeded = true; break; }

        bool topBorderNotWhite = true;
        while ((topBorderNotWhite || !atTop) && up >= 0) {
            topBorderNotWhite = wrd_contains_black_point(image, left, right, up, true);
            if (topBorderNotWhite) { up--; aBlackPointFoundOnBorder = true; atTop = true; }
            else if (!atTop) { up--; }
        }
        if (up < 0) { sizeExceeded = true; break; }
    }

    if (sizeExceeded) return false;

    int maxSize = right - left;

    PointF z; bool zf = false;
    for (int i = 1; !zf && i < maxSize; i++)
        zf = wrd_black_on_segment(image, left, down - i, left + i, down, &z);
    if (!zf) return false;

    PointF t; bool tf = false;
    for (int i = 1; !tf && i < maxSize; i++)
        tf = wrd_black_on_segment(image, left, up + i, left + i, up, &t);
    if (!tf) return false;

    PointF x; bool xf = false;
    for (int i = 1; !xf && i < maxSize; i++)
        xf = wrd_black_on_segment(image, right, up + i, right - i, up, &x);
    if (!xf) return false;

    PointF y; bool yf = false;
    for (int i = 1; !yf && i < maxSize; i++)
        yf = wrd_black_on_segment(image, right, down - i, right - i, down, &y);
    if (!yf) return false;

    wrd_center_edges(image, y, z, x, t, out);
    return true;
}

/* ================================================================== */
/*  Detector                                                          */
/* ================================================================== */

static const int EXPECTED_CORNER_BITS[4] = { 0xee0, 0x1dc, 0x83b, 0x707 };

typedef struct {
    const BitMatrix *image;
    bool compact;
    int nbLayers;
    int nbDataBlocks;
    int nbCenterLayers;
    int shift;
} Detector;

static bool det_is_valid_xy(const Detector *d, int x, int y) {
    return x >= 0 && x < d->image->width && y >= 0 && y < d->image->height;
}

static bool det_is_valid_pf(const Detector *d, PointF p) {
    int x = mu_round(p.x);
    int y = mu_round(p.y);
    return det_is_valid_xy(d, x, y);
}

static PointI det_first_different(const Detector *d, PointI init, bool color,
                                  int dx, int dy) {
    int x = init.x + dx;
    int y = init.y + dy;
    while (det_is_valid_xy(d, x, y) && bm_get(d->image, x, y) == color) {
        x += dx; y += dy;
    }
    x -= dx; y -= dy;
    while (det_is_valid_xy(d, x, y) && bm_get(d->image, x, y) == color) x += dx;
    x -= dx;
    while (det_is_valid_xy(d, x, y) && bm_get(d->image, x, y) == color) y += dy;
    y -= dy;
    return (PointI){ x, y };
}

/* getColor: 1 if segment >90% black, -1 if >90% white, 0 otherwise. */
static int det_get_color(const Detector *d, PointI p1, PointI p2) {
    float dist = mu_distance_i(p1.x, p1.y, p2.x, p2.y);
    if (dist == 0.0f) return 0;
    float dx = (p2.x - p1.x) / dist;
    float dy = (p2.y - p1.y) / dist;
    int error = 0;
    float px = (float)p1.x;
    float py = (float)p1.y;
    bool colorModel = bm_get(d->image, p1.x, p1.y);
    int iMax = (int)floorf(dist);
    for (int i = 0; i < iMax; i++) {
        if (bm_get(d->image, mu_round(px), mu_round(py)) != colorModel) error++;
        px += dx; py += dy;
    }
    float errRatio = error / dist;
    if (errRatio > 0.1f && errRatio < 0.9f) return 0;
    return ((errRatio <= 0.1f) == colorModel) ? 1 : -1;
}

static bool det_is_white_or_black_rect(const Detector *d, PointI p1, PointI p2,
                                       PointI p3, PointI p4) {
    int corr = 3;
    int w = d->image->width, h = d->image->height;
    p1 = (PointI){ (p1.x - corr > 0 ? p1.x - corr : 0),
                   (p1.y + corr < h - 1 ? p1.y + corr : h - 1) };
    p2 = (PointI){ (p2.x - corr > 0 ? p2.x - corr : 0),
                   (p2.y - corr > 0 ? p2.y - corr : 0) };
    {
        int p3x = (p3.x + corr < w - 1 ? p3.x + corr : w - 1);
        int p3ym = (p3.y - corr < h - 1 ? p3.y - corr : h - 1);
        int p3y = (p3ym > 0 ? p3ym : 0);
        p3 = (PointI){ p3x, p3y };
    }
    p4 = (PointI){ (p4.x + corr < w - 1 ? p4.x + corr : w - 1),
                   (p4.y + corr < h - 1 ? p4.y + corr : h - 1) };

    int cInit = det_get_color(d, p4, p1);
    if (cInit == 0) return false;
    int c = det_get_color(d, p1, p2);
    if (c != cInit) return false;
    c = det_get_color(d, p2, p3);
    if (c != cInit) return false;
    c = det_get_color(d, p3, p4);
    return c == cInit;
}

/* expandSquare(cornerPoints[4], oldSide, newSide) -> out[4] */
static void det_expand_square(const PointF cp[4], int oldSide, int newSide,
                              PointF out[4]) {
    float ratio = newSide / (2.0f * oldSide);
    float dx = cp[0].x - cp[2].x;
    float dy = cp[0].y - cp[2].y;
    float centerx = (cp[0].x + cp[2].x) / 2.0f;
    float centery = (cp[0].y + cp[2].y) / 2.0f;
    out[0] = (PointF){ centerx + ratio * dx, centery + ratio * dy };
    out[2] = (PointF){ centerx - ratio * dx, centery - ratio * dy };

    dx = cp[1].x - cp[3].x;
    dy = cp[1].y - cp[3].y;
    centerx = (cp[1].x + cp[3].x) / 2.0f;
    centery = (cp[1].y + cp[3].y) / 2.0f;
    out[1] = (PointF){ centerx + ratio * dx, centery + ratio * dy };
    out[3] = (PointF){ centerx - ratio * dx, centery - ratio * dy };
}

static void det_matrix_center(Detector *d, PointI *out) {
    const BitMatrix *image = d->image;
    PointF cp[4];
    PointF pA, pB, pC, pD;

    if (white_rect_detect(image, WRD_INIT_SIZE, image->width / 2, image->height / 2, cp)) {
        pA = cp[0]; pB = cp[1]; pC = cp[2]; pD = cp[3];
    } else {
        int cx0 = image->width / 2;
        int cy0 = image->height / 2;
        PointI a = det_first_different(d, (PointI){ cx0 + 7, cy0 - 7 }, false, 1, -1);
        PointI b = det_first_different(d, (PointI){ cx0 + 7, cy0 + 7 }, false, 1, 1);
        PointI c = det_first_different(d, (PointI){ cx0 - 7, cy0 + 7 }, false, -1, 1);
        PointI e = det_first_different(d, (PointI){ cx0 - 7, cy0 - 7 }, false, -1, -1);
        pA = (PointF){ (float)a.x, (float)a.y };
        pB = (PointF){ (float)b.x, (float)b.y };
        pC = (PointF){ (float)c.x, (float)c.y };
        pD = (PointF){ (float)e.x, (float)e.y };
    }

    int cx = mu_round((pA.x + pD.x + pB.x + pC.x) / 4.0f);
    int cy = mu_round((pA.y + pD.y + pB.y + pC.y) / 4.0f);

    if (white_rect_detect(image, 15, cx, cy, cp)) {
        pA = cp[0]; pB = cp[1]; pC = cp[2]; pD = cp[3];
    } else {
        PointI a = det_first_different(d, (PointI){ cx + 7, cy - 7 }, false, 1, -1);
        PointI b = det_first_different(d, (PointI){ cx + 7, cy + 7 }, false, 1, 1);
        PointI c = det_first_different(d, (PointI){ cx - 7, cy + 7 }, false, -1, 1);
        PointI e = det_first_different(d, (PointI){ cx - 7, cy - 7 }, false, -1, -1);
        pA = (PointF){ (float)a.x, (float)a.y };
        pB = (PointF){ (float)b.x, (float)b.y };
        pC = (PointF){ (float)c.x, (float)c.y };
        pD = (PointF){ (float)e.x, (float)e.y };
    }

    cx = mu_round((pA.x + pD.x + pB.x + pC.x) / 4.0f);
    cy = mu_round((pA.y + pD.y + pB.y + pC.y) / 4.0f);
    *out = (PointI){ cx, cy };
}

/* getBullsEyeCorners(pCenter) -> out[4]. Returns false on NotFound. */
static bool det_bulls_eye_corners(Detector *d, PointI pCenter, PointF out[4]) {
    PointI pina = pCenter, pinb = pCenter, pinc = pCenter, pind = pCenter;
    bool color = true;

    for (d->nbCenterLayers = 1; d->nbCenterLayers < 9; d->nbCenterLayers++) {
        PointI pouta = det_first_different(d, pina, color, 1, -1);
        PointI poutb = det_first_different(d, pinb, color, 1, 1);
        PointI poutc = det_first_different(d, pinc, color, -1, 1);
        PointI poutd = det_first_different(d, pind, color, -1, -1);

        if (d->nbCenterLayers > 2) {
            float q = mu_distance_i(poutd.x, poutd.y, pouta.x, pouta.y) * d->nbCenterLayers
                      / (mu_distance_i(pind.x, pind.y, pina.x, pina.y) * (d->nbCenterLayers + 2));
            if (q < 0.75f || q > 1.25f ||
                !det_is_white_or_black_rect(d, pouta, poutb, poutc, poutd)) {
                break;
            }
        }
        pina = pouta; pinb = poutb; pinc = poutc; pind = poutd;
        color = !color;
    }

    if (d->nbCenterLayers != 5 && d->nbCenterLayers != 7) return false;
    d->compact = (d->nbCenterLayers == 5);

    PointF cp[4] = {
        { pina.x + 0.5f, pina.y - 0.5f },
        { pinb.x + 0.5f, pinb.y + 0.5f },
        { pinc.x - 0.5f, pinc.y + 0.5f },
        { pind.x - 0.5f, pind.y - 0.5f }
    };
    det_expand_square(cp, 2 * d->nbCenterLayers - 3, 2 * d->nbCenterLayers, out);
    return true;
}

/* sampleLine(p1, p2, size) */
static int det_sample_line(const Detector *d, PointF p1, PointF p2, int size) {
    int result = 0;
    float dd = mu_distance_f(p1.x, p1.y, p2.x, p2.y);
    float moduleSize = dd / size;
    float px = p1.x, py = p1.y;
    float dx = moduleSize * (p2.x - p1.x) / dd;
    float dy = moduleSize * (p2.y - p1.y) / dd;
    for (int i = 0; i < size; i++) {
        if (bm_get(d->image, mu_round(px + i * dx), mu_round(py + i * dy)))
            result |= 1 << (size - i - 1);
    }
    return result;
}

/* getRotation(sides, length). Returns shift in [0,3], or -1 on NotFound. */
static int det_get_rotation(const int sides[4], int length) {
    int cornerBits = 0;
    for (int i = 0; i < 4; i++) {
        int side = sides[i];
        int t = ((side >> (length - 2)) << 1) + (side & 1);
        cornerBits = (cornerBits << 3) + t;
    }
    cornerBits = ((cornerBits & 1) << 11) + (cornerBits >> 1);
    for (int shift = 0; shift < 4; shift++) {
        if (__builtin_popcount((unsigned)(cornerBits ^ EXPECTED_CORNER_BITS[shift])) <= 2)
            return shift;
    }
    return -1;
}

/* getCorrectedParameterData(parameterData, compact). Returns false on NotFound. */
static bool det_corrected_parameter(uint64_t parameterData, bool compact, int *out) {
    int numCodewords, numDataCodewords;
    if (compact) { numCodewords = 7; numDataCodewords = 2; }
    else { numCodewords = 10; numDataCodewords = 4; }
    int numECCodewords = numCodewords - numDataCodewords;

    int parameterWords[10];
    for (int i = numCodewords - 1; i >= 0; --i) {
        parameterWords[i] = (int)(parameterData & 0xF);
        parameterData >>= 4;
    }
    if (rs_decode(gf_aztec_param(), parameterWords, numCodewords, numECCodewords) != 0)
        return false;

    int result = 0;
    for (int i = 0; i < numDataCodewords; i++)
        result = (result << 4) + parameterWords[i];
    *out = result;
    return true;
}

/* extractParameters(bullsEyeCorners). Returns false on NotFound. */
static bool det_extract_parameters(Detector *d, const PointF corners[4]) {
    if (!det_is_valid_pf(d, corners[0]) || !det_is_valid_pf(d, corners[1]) ||
        !det_is_valid_pf(d, corners[2]) || !det_is_valid_pf(d, corners[3]))
        return false;

    int length = 2 * d->nbCenterLayers;
    int sides[4] = {
        det_sample_line(d, corners[0], corners[1], length),
        det_sample_line(d, corners[1], corners[2], length),
        det_sample_line(d, corners[2], corners[3], length),
        det_sample_line(d, corners[3], corners[0], length)
    };

    int shift = det_get_rotation(sides, length);
    if (shift < 0) return false;
    d->shift = shift;

    uint64_t parameterData = 0;
    for (int i = 0; i < 4; i++) {
        int side = sides[(shift + i) % 4];
        if (d->compact) {
            parameterData <<= 7;
            parameterData += (side >> 1) & 0x7F;
        } else {
            parameterData <<= 10;
            parameterData += (uint64_t)(((side >> 2) & (0x1f << 5)) + ((side >> 1) & 0x1F));
        }
    }

    int correctedData;
    if (!det_corrected_parameter(parameterData, d->compact, &correctedData))
        return false;

    if (d->compact) {
        d->nbLayers = (correctedData >> 6) + 1;
        d->nbDataBlocks = (correctedData & 0x3F) + 1;
    } else {
        d->nbLayers = (correctedData >> 11) + 1;
        d->nbDataBlocks = (correctedData & 0x7FF) + 1;
    }
    return true;
}

static int det_get_dimension(const Detector *d) {
    if (d->compact) return 4 * d->nbLayers + 11;
    return 4 * d->nbLayers + 2 * ((2 * d->nbLayers + 6) / 15) + 15;
}

static BitMatrix *det_sample_grid(Detector *d, PointF topLeft, PointF topRight,
                                  PointF bottomRight, PointF bottomLeft) {
    int dimension = det_get_dimension(d);
    float low = dimension / 2.0f - d->nbCenterLayers;
    float high = dimension / 2.0f + d->nbCenterLayers;

    PTransform transform = pt_quad_to_quad(
        low, low, high, low, high, high, low, high,
        topLeft.x, topLeft.y, topRight.x, topRight.y,
        bottomRight.x, bottomRight.y, bottomLeft.x, bottomLeft.y);
    return grid_sample(d->image, dimension, &transform);
}

/* ================================================================== */
/*  Public entry                                                      */
/* ================================================================== */

AztecDetectorResult *aztec_detect(const BitMatrix *image, bool mirror) {
    Detector d;
    d.image = image;
    d.compact = false;
    d.nbLayers = d.nbDataBlocks = d.nbCenterLayers = d.shift = 0;

    PointI pCenter;
    det_matrix_center(&d, &pCenter);

    PointF bulls[4];
    if (!det_bulls_eye_corners(&d, pCenter, bulls)) return NULL;

    if (mirror) {
        PointF tmp = bulls[0];
        bulls[0] = bulls[2];
        bulls[2] = tmp;
    }

    if (!det_extract_parameters(&d, bulls)) return NULL;

    BitMatrix *bits = det_sample_grid(&d,
        bulls[d.shift % 4], bulls[(d.shift + 1) % 4],
        bulls[(d.shift + 2) % 4], bulls[(d.shift + 3) % 4]);
    if (!bits) return NULL;

    AztecDetectorResult *r = (AztecDetectorResult *)malloc(sizeof(AztecDetectorResult));
    if (!r) { bm_free(bits); return NULL; }
    r->bits = bits;
    r->compact = d.compact;
    r->nb_layers = d.nbLayers;
    r->nb_datablocks = d.nbDataBlocks;
    return r;
}

void aztec_detector_result_free(AztecDetectorResult *r) {
    if (!r) return;
    bm_free(r->bits);
    free(r);
}
