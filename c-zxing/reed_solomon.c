/*
 * reed_solomon.c -- Reed-Solomon error correction for ZXing barcode decoding.
 *
 * Ported from ZXing 3.5.2:
 *   com.google.zxing.common.reedsolomon.GenericGF
 *   com.google.zxing.common.reedsolomon.GenericGFPoly
 *   com.google.zxing.common.reedsolomon.ReedSolomonDecoder
 *
 * Binary Galois fields GF(2^n) use XOR + exp/log tables.
 * PDF417 uses GF(929), a prime field with modular arithmetic.
 */

#include "zxing.h"

/* ================================================================== */
/*  Galois Field GF(2^n) construction                                 */
/* ================================================================== */

/*
 * Build exp and log tables from the primitive polynomial.
 * Matches GenericGF constructor:
 *   x = 1
 *   for i in [0, size):
 *     exp[i] = x
 *     x <<= 1
 *     if x >= size: x ^= primitive
 *   for i in [0, size-1):
 *     log[exp[i]] = i
 */
static GaloisField *gf_create(int primitive, int size, int gen_base) {
    GaloisField *gf = (GaloisField *)malloc(sizeof(GaloisField));
    if (!gf) return NULL;
    gf->size      = size;
    gf->primitive = primitive;
    gf->gen_base  = gen_base;
    gf->exp_table = (int *)malloc(sizeof(int) * (size_t)size);
    gf->log_table = (int *)malloc(sizeof(int) * (size_t)size);
    if (!gf->exp_table || !gf->log_table) {
        free(gf->exp_table);
        free(gf->log_table);
        free(gf);
        return NULL;
    }

    int x = 1;
    for (int i = 0; i < size; i++) {
        gf->exp_table[i] = x;
        x <<= 1;
        if (x >= size)
            x ^= primitive;
    }

    memset(gf->log_table, 0, sizeof(int) * (size_t)size);
    for (int i = 0; i < size - 1; i++)
        gf->log_table[gf->exp_table[i]] = i;
    /* log_table[0] is undefined (log of zero) */

    return gf;
}

/* Singleton fields, lazily initialized */
static GaloisField *_gf_qr       = NULL;
static GaloisField *_gf_dm       = NULL;
static GaloisField *_gf_az6      = NULL;
static GaloisField *_gf_az8      = NULL;
static GaloisField *_gf_az10     = NULL;
static GaloisField *_gf_az12     = NULL;
static GaloisField *_gf_az_param = NULL;
static GaloisField *_gf_maxicode = NULL;

GaloisField *gf_qr_code(void)      { if (!_gf_qr)       _gf_qr       = gf_create(0x011D, 256,  0); return _gf_qr; }
GaloisField *gf_data_matrix(void)   { if (!_gf_dm)       _gf_dm       = gf_create(0x012D, 256,  1); return _gf_dm; }
GaloisField *gf_aztec_data_6(void)  { if (!_gf_az6)      _gf_az6      = gf_create(0x0043, 64,   1); return _gf_az6; }
GaloisField *gf_aztec_data_8(void)  { if (!_gf_az8)      _gf_az8      = gf_create(0x012D, 256,  1); return _gf_az8; }
GaloisField *gf_aztec_data_10(void) { if (!_gf_az10)     _gf_az10     = gf_create(0x0409, 1024, 1); return _gf_az10; }
GaloisField *gf_aztec_data_12(void) { if (!_gf_az12)     _gf_az12     = gf_create(0x1069, 4096, 1); return _gf_az12; }
GaloisField *gf_aztec_param(void)   { if (!_gf_az_param) _gf_az_param = gf_create(0x0013, 16,   1); return _gf_az_param; }
GaloisField *gf_maxicode(void)      { if (!_gf_maxicode) _gf_maxicode = gf_create(0x0043, 64,   1); return _gf_maxicode; }

int gf_exp(const GaloisField *gf, int a) {
    return gf->exp_table[a];
}

int gf_log(const GaloisField *gf, int a) {
    /* a must be nonzero */
    return gf->log_table[a];
}

int gf_multiply(const GaloisField *gf, int a, int b) {
    if (a == 0 || b == 0) return 0;
    return gf->exp_table[(gf->log_table[a] + gf->log_table[b]) % (gf->size - 1)];
}

int gf_inverse(const GaloisField *gf, int a) {
    /* a must be nonzero */
    return gf->exp_table[(gf->size - 1) - gf->log_table[a]];
}

/* ================================================================== */
/*  Polynomial over GF(2^n)                                           */
/*  Coefficients stored highest-degree first:                         */
/*    coeffs[0]*x^degree + ... + coeffs[degree]                       */
/*  The zero polynomial has a single coefficient of 0.                */
/* ================================================================== */

typedef struct {
    int *c;     /* heap-allocated coefficients */
    int  len;   /* number of coefficients = degree + 1 */
} Poly;

static Poly poly_new(const int *coeffs, int len) {
    Poly p;
    /* Strip leading zeros, keep at least one element */
    int skip = 0;
    while (skip < len - 1 && coeffs[skip] == 0)
        skip++;
    p.len = len - skip;
    p.c = (int *)malloc(sizeof(int) * (size_t)p.len);
    memcpy(p.c, coeffs + skip, sizeof(int) * (size_t)p.len);
    return p;
}

static void poly_free(Poly *p) {
    free(p->c);
    p->c = NULL;
    p->len = 0;
}

static int poly_degree(const Poly *p)    { return p->len - 1; }
static int poly_leading(const Poly *p)   { return p->c[0]; }
static bool poly_is_zero(const Poly *p)  { return p->c[0] == 0 && p->len == 1; }

static int poly_eval(const GaloisField *gf, const Poly *p, int a) {
    if (a == 0) return p->c[p->len - 1];
    int result = p->c[0];
    for (int i = 1; i < p->len; i++)
        result = gf_multiply(gf, a, result) ^ p->c[i];
    return result;
}

/* a + b  (XOR of coefficients, since in GF(2^n) addition = subtraction = XOR) */
static Poly poly_add(const GaloisField *gf, const Poly *a, const Poly *b) {
    (void)gf;
    if (poly_is_zero(a)) return poly_new(b->c, b->len);
    if (poly_is_zero(b)) return poly_new(a->c, a->len);

    const Poly *shorter = a, *longer = b;
    if (a->len > b->len) { shorter = b; longer = a; }

    int *sum = (int *)malloc(sizeof(int) * (size_t)longer->len);
    int diff = longer->len - shorter->len;
    memcpy(sum, longer->c, sizeof(int) * (size_t)diff);
    for (int i = diff; i < longer->len; i++)
        sum[i] = shorter->c[i - diff] ^ longer->c[i];

    Poly result = poly_new(sum, longer->len);
    free(sum);
    return result;
}

/* a * scalar */
static Poly poly_mul_scalar(const GaloisField *gf, const Poly *a, int scalar) {
    if (scalar == 0) { int z = 0; return poly_new(&z, 1); }
    if (scalar == 1) return poly_new(a->c, a->len);
    int *prod = (int *)malloc(sizeof(int) * (size_t)a->len);
    for (int i = 0; i < a->len; i++)
        prod[i] = gf_multiply(gf, a->c[i], scalar);
    Poly result = poly_new(prod, a->len);
    free(prod);
    return result;
}

/* a * coeff * x^degree */
static Poly poly_mul_monomial(const GaloisField *gf, const Poly *a,
                              int degree, int coeff) {
    if (coeff == 0) { int z = 0; return poly_new(&z, 1); }
    int new_len = a->len + degree;
    int *prod = (int *)calloc((size_t)new_len, sizeof(int));
    for (int i = 0; i < a->len; i++)
        prod[i] = gf_multiply(gf, a->c[i], coeff);
    Poly result = poly_new(prod, new_len);
    free(prod);
    return result;
}

/* a * b */
static Poly poly_multiply(const GaloisField *gf, const Poly *a, const Poly *b) {
    if (poly_is_zero(a) || poly_is_zero(b)) {
        int z = 0;
        return poly_new(&z, 1);
    }
    int plen = a->len + b->len - 1;
    int *prod = (int *)calloc((size_t)plen, sizeof(int));
    for (int i = 0; i < a->len; i++)
        for (int j = 0; j < b->len; j++)
            prod[i + j] ^= gf_multiply(gf, a->c[i], b->c[j]);
    Poly result = poly_new(prod, plen);
    free(prod);
    return result;
}

/* ================================================================== */
/*  ZXing's Euclidean algorithm (runEuclideanAlgorithm)               */
/*  Computes error locator (sigma) and error evaluator (omega) from   */
/*  the syndrome polynomial.                                          */
/* ================================================================== */

static int run_euclidean(const GaloisField *gf, int num_ec,
                         const Poly *syndrome,
                         Poly *sigma_out, Poly *omega_out) {
    /* a = x^numEC */
    int *ac = (int *)calloc((size_t)(num_ec + 1), sizeof(int));
    ac[0] = 1;
    Poly a = poly_new(ac, num_ec + 1);
    free(ac);

    Poly b = poly_new(syndrome->c, syndrome->len);

    Poly r_last = a;
    Poly r      = b;

    int zero = 0, one = 1;
    Poly t_last = poly_new(&zero, 1);
    Poly t      = poly_new(&one, 1);

    int half = num_ec / 2;

    /* Loop until degree(r) < numEC/2 */
    while (poly_degree(&r) >= half) {
        Poly r_last_last = r_last;
        Poly t_last_last = t_last;
        r_last = r;
        t_last = t;

        if (poly_is_zero(&r_last)) {
            /* Euclidean algo hit zero -- uncorrectable */
            poly_free(&r_last_last);
            poly_free(&t_last_last);
            poly_free(&r_last);
            poly_free(&t_last);
            return -1;
        }

        r = r_last_last;
        r_last_last.c = NULL; r_last_last.len = 0; /* ownership transferred to r */
        int z = 0;
        Poly q = poly_new(&z, 1);
        int denom_inv = gf_inverse(gf, poly_leading(&r_last));

        while (poly_degree(&r) >= poly_degree(&r_last) && !poly_is_zero(&r)) {
            int deg_diff = poly_degree(&r) - poly_degree(&r_last);
            int scale = gf_multiply(gf, poly_leading(&r), denom_inv);

            /* q += scale * x^degDiff */
            int *mc = (int *)calloc((size_t)(deg_diff + 1), sizeof(int));
            mc[0] = scale;
            Poly mono = poly_new(mc, deg_diff + 1);
            free(mc);
            Poly new_q = poly_add(gf, &q, &mono);
            poly_free(&q);
            poly_free(&mono);
            q = new_q;

            /* r -= rLast * scale * x^degDiff  (subtraction = XOR in GF(2^n)) */
            Poly scaled = poly_mul_monomial(gf, &r_last, deg_diff, scale);
            Poly new_r = poly_add(gf, &r, &scaled);
            poly_free(&scaled);
            poly_free(&r);
            r = new_r;
        }

        /* t = q * tLast + tLastLast  (+ is XOR) */
        Poly qt = poly_multiply(gf, &q, &t_last);
        t = poly_add(gf, &qt, &t_last_last);
        poly_free(&qt);
        poly_free(&q);
        poly_free(&r_last_last);
        poly_free(&t_last_last);

        if (poly_degree(&r) >= poly_degree(&r_last)) {
            poly_free(&r);
            poly_free(&r_last);
            poly_free(&t);
            poly_free(&t_last);
            return -1;
        }
    }

    int sigma_at_zero = t.c[t.len - 1];  /* constant term = getCoefficient(0) */
    if (sigma_at_zero == 0) {
        poly_free(&r); poly_free(&r_last);
        poly_free(&t); poly_free(&t_last);
        return -1;
    }

    int inv = gf_inverse(gf, sigma_at_zero);
    *sigma_out = poly_mul_scalar(gf, &t, inv);
    *omega_out = poly_mul_scalar(gf, &r, inv);

    poly_free(&r); poly_free(&r_last);
    poly_free(&t); poly_free(&t_last);
    return 0;
}

/* ================================================================== */
/*  Chien search + Forney algorithm + top-level rs_decode             */
/* ================================================================== */

/*
 * Chien search: find roots of sigma by evaluating at alpha^(-i).
 * Returns number of roots found, or -1 if count != degree(sigma).
 */
static int chien_search(const GaloisField *gf, const Poly *sigma,
                        int *error_locations, int max_errors) {
    int num_errors = poly_degree(sigma);
    if (num_errors > max_errors) return -1;

    /* Shortcut for degree-1: after normalization (constant=1), sigma(x) = s1*x + 1.
     * Root is 1/s1, error location = inverse(root) = s1 = coefficient of x^1.
     * ZXing: errorLocator.getCoefficient(1) */
    if (num_errors == 1) {
        error_locations[0] = sigma->c[sigma->len - 1 - 1]; /* coeff of x^1 */
        return 1;
    }

    int found = 0;
    for (int i = 1; i < gf->size && found < num_errors; i++) {
        if (poly_eval(gf, sigma, i) == 0)
            error_locations[found++] = gf_inverse(gf, i);
    }
    return (found == num_errors) ? found : -1;
}

/*
 * Forney algorithm: compute error magnitudes.
 *
 * For each error position Xi (= alpha^(-position)):
 *   magnitude = Xi * omega(Xi^-1) / denominator
 * where denominator = product over j!=i of (1 - Xj * Xi^-1)
 *
 * The Xi multiplication is only applied when gen_base != 0.
 */
static int forney(const GaloisField *gf,
                  const Poly *sigma, const Poly *omega,
                  const int *error_locations, int num_errors,
                  int *magnitudes) {
    (void)sigma;
    for (int i = 0; i < num_errors; i++) {
        int xi_inv = gf_inverse(gf, error_locations[i]);
        int omega_val = poly_eval(gf, omega, xi_inv);

        /* Denominator from other error locations */
        int denom = 1;
        for (int j = 0; j < num_errors; j++) {
            if (j == i) continue;
            int term = gf_multiply(gf, error_locations[j], xi_inv);
            denom = gf_multiply(gf, denom, term ^ 1);
        }
        if (denom == 0) return -1;

        int mag = gf_multiply(gf, omega_val, gf_inverse(gf, denom));
        if (gf->gen_base != 0)
            mag = gf_multiply(gf, mag, xi_inv);
        magnitudes[i] = mag;
    }
    return 0;
}

int rs_decode(const GaloisField *gf, int *received, int len, int num_ec) {
    /* Build received polynomial */
    Poly recv = poly_new(received, len);

    /* Compute syndromes: S_i = recv(alpha^(genBase + i)) for i = 0..numEC-1 */
    int *synd = (int *)malloc(sizeof(int) * (size_t)num_ec);
    if (!synd) { poly_free(&recv); return -1; }

    bool all_zero = true;
    for (int i = 0; i < num_ec; i++) {
        int eval = poly_eval(gf, &recv, gf_exp(gf, i + gf->gen_base));
        synd[num_ec - 1 - i] = eval;   /* ZXing stores in reverse */
        if (eval != 0) all_zero = false;
    }
    poly_free(&recv);

    if (all_zero) {
        free(synd);
        return 0;   /* no errors detected */
    }

    Poly syndrome = poly_new(synd, num_ec);
    free(synd);

    /* Extended Euclidean algorithm */
    Poly sigma, omega;
    if (run_euclidean(gf, num_ec, &syndrome, &sigma, &omega) != 0) {
        poly_free(&syndrome);
        return -1;
    }
    poly_free(&syndrome);

    /* Chien search: find error locations */
    int num_errors = poly_degree(&sigma);
    int *locations = (int *)malloc(sizeof(int) * (size_t)num_errors);
    if (!locations || chien_search(gf, &sigma, locations, num_errors) < 0) {
        free(locations);
        poly_free(&sigma); poly_free(&omega);
        return -1;
    }

    /* Forney algorithm: find error magnitudes */
    int *mags = (int *)malloc(sizeof(int) * (size_t)num_errors);
    if (!mags || forney(gf, &sigma, &omega, locations, num_errors, mags) != 0) {
        free(mags); free(locations);
        poly_free(&sigma); poly_free(&omega);
        return -1;
    }

    /* Apply corrections */
    for (int i = 0; i < num_errors; i++) {
        int position = len - 1 - gf_log(gf, locations[i]);
        if (position < 0 || position >= len) {
            free(mags); free(locations);
            poly_free(&sigma); poly_free(&omega);
            return -1;
        }
        received[position] ^= mags[i];
    }

    free(mags);
    free(locations);
    poly_free(&sigma);
    poly_free(&omega);
    return 0;
}

/* ================================================================== */
/*  PDF417: Reed-Solomon over GF(929) (prime field)                   */
/*                                                                    */
/*  Arithmetic: mod 929, generator root alpha = 3, gen_base = 0.      */
/*  ZXing uses gen_base=0 for PDF417 (evaluates at 3^0, 3^1, ...).   */
/* ================================================================== */

#define PDF_MOD   929
#define PDF_ALPHA 3

static int pdf_mod(int a) {
    return ((a % PDF_MOD) + PDF_MOD) % PDF_MOD;
}

static int pdf_mul(int a, int b) {
    return (int)(((long long)a * b) % PDF_MOD);
}

static int pdf_pow(int base, int exp) {
    int result = 1;
    base = pdf_mod(base);
    while (exp > 0) {
        if (exp & 1) result = pdf_mul(result, base);
        base = pdf_mul(base, base);
        exp >>= 1;
    }
    return result;
}

static int pdf_inv(int a) {
    return pdf_pow(a, PDF_MOD - 2);
}

/* ── PDF417 polynomial (mod 929) ──────────────────────────────────── */

typedef struct {
    int *c;
    int  len;
} P9;

static P9 p9_new(const int *coeffs, int len) {
    P9 p;
    int skip = 0;
    while (skip < len - 1 && coeffs[skip] == 0) skip++;
    p.len = len - skip;
    p.c = (int *)malloc(sizeof(int) * (size_t)p.len);
    memcpy(p.c, coeffs + skip, sizeof(int) * (size_t)p.len);
    return p;
}

static void p9_free(P9 *p) { free(p->c); p->c = NULL; p->len = 0; }
static int  p9_degree(const P9 *p)   { return p->len - 1; }
static int  p9_leading(const P9 *p)  { return p->c[0]; }
static bool p9_is_zero(const P9 *p)  { return p->c[0] == 0 && p->len == 1; }

static int p9_eval(const P9 *p, int a) {
    if (a == 0) return p->c[p->len - 1];
    int result = p->c[0];
    for (int i = 1; i < p->len; i++)
        result = pdf_mod(pdf_mul(a, result) + p->c[i]);
    return result;
}

static P9 p9_add(const P9 *a, const P9 *b) {
    const P9 *shorter = a, *longer = b;
    if (a->len > b->len) { shorter = b; longer = a; }
    int *sum = (int *)malloc(sizeof(int) * (size_t)longer->len);
    int diff = longer->len - shorter->len;
    for (int i = 0; i < diff; i++)
        sum[i] = longer->c[i];
    for (int i = diff; i < longer->len; i++)
        sum[i] = pdf_mod(shorter->c[i - diff] + longer->c[i]);
    P9 result = p9_new(sum, longer->len);
    free(sum);
    return result;
}

static P9 p9_neg(const P9 *a) {
    int *neg = (int *)malloc(sizeof(int) * (size_t)a->len);
    for (int i = 0; i < a->len; i++)
        neg[i] = pdf_mod(-a->c[i]);
    P9 result = p9_new(neg, a->len);
    free(neg);
    return result;
}

static P9 p9_sub(const P9 *a, const P9 *b) {
    P9 nb = p9_neg(b);
    P9 result = p9_add(a, &nb);
    p9_free(&nb);
    return result;
}

static P9 p9_mul_scalar(const P9 *a, int scalar) {
    scalar = pdf_mod(scalar);
    if (scalar == 0) { int z = 0; return p9_new(&z, 1); }
    int *prod = (int *)malloc(sizeof(int) * (size_t)a->len);
    for (int i = 0; i < a->len; i++)
        prod[i] = pdf_mul(a->c[i], scalar);
    P9 result = p9_new(prod, a->len);
    free(prod);
    return result;
}

static P9 p9_mul_monomial(const P9 *a, int degree, int coeff) {
    coeff = pdf_mod(coeff);
    if (coeff == 0) { int z = 0; return p9_new(&z, 1); }
    int new_len = a->len + degree;
    int *prod = (int *)calloc((size_t)new_len, sizeof(int));
    for (int i = 0; i < a->len; i++)
        prod[i] = pdf_mul(a->c[i], coeff);
    P9 result = p9_new(prod, new_len);
    free(prod);
    return result;
}

static P9 p9_multiply(const P9 *a, const P9 *b) {
    if (p9_is_zero(a) || p9_is_zero(b)) { int z = 0; return p9_new(&z, 1); }
    int plen = a->len + b->len - 1;
    int *prod = (int *)calloc((size_t)plen, sizeof(int));
    for (int i = 0; i < a->len; i++)
        for (int j = 0; j < b->len; j++)
            prod[i + j] = pdf_mod(prod[i + j] + pdf_mul(a->c[i], b->c[j]));
    P9 result = p9_new(prod, plen);
    free(prod);
    return result;
}

static int run_euclidean_929(int num_ec, const P9 *syndrome,
                             P9 *sigma_out, P9 *omega_out) {
    int *ac = (int *)calloc((size_t)(num_ec + 1), sizeof(int));
    ac[0] = 1;
    P9 a = p9_new(ac, num_ec + 1);
    free(ac);

    P9 b = p9_new(syndrome->c, syndrome->len);
    P9 r_last = a, r = b;

    int zero = 0, one = 1;
    P9 t_last = p9_new(&zero, 1);
    P9 t      = p9_new(&one, 1);

    int half = num_ec / 2;

    while (p9_degree(&r) >= half) {
        P9 r_last_last = r_last;
        P9 t_last_last = t_last;
        r_last = r;
        t_last = t;

        if (p9_is_zero(&r_last)) {
            p9_free(&r_last_last); p9_free(&t_last_last);
            p9_free(&r_last);     p9_free(&t_last);
            return -1;
        }

        r = r_last_last;
        r_last_last.c = NULL; r_last_last.len = 0; /* ownership transferred to r */
        int z = 0;
        P9 q = p9_new(&z, 1);
        int denom_inv = pdf_inv(p9_leading(&r_last));

        while (p9_degree(&r) >= p9_degree(&r_last) && !p9_is_zero(&r)) {
            int deg_diff = p9_degree(&r) - p9_degree(&r_last);
            int scale = pdf_mul(p9_leading(&r), denom_inv);

            int *mc = (int *)calloc((size_t)(deg_diff + 1), sizeof(int));
            mc[0] = scale;
            P9 mono = p9_new(mc, deg_diff + 1);
            free(mc);
            P9 new_q = p9_add(&q, &mono);
            p9_free(&q); p9_free(&mono);
            q = new_q;

            P9 scaled = p9_mul_monomial(&r_last, deg_diff, scale);
            P9 new_r = p9_sub(&r, &scaled);
            p9_free(&scaled); p9_free(&r);
            r = new_r;
        }

        /* t = -(q * tLast - tLastLast) = tLastLast - q * tLast */
        /* ZXing: t = q.multiply(tLast).subtract(tLastLast).negative() */
        P9 qt = p9_multiply(&q, &t_last);
        P9 diff_p = p9_sub(&qt, &t_last_last);
        t = p9_neg(&diff_p);
        p9_free(&qt); p9_free(&diff_p);
        p9_free(&q);
        p9_free(&r_last_last); p9_free(&t_last_last);

        if (p9_degree(&r) >= p9_degree(&r_last)) {
            p9_free(&r); p9_free(&r_last);
            p9_free(&t); p9_free(&t_last);
            return -1;
        }
    }

    int sl = t.c[t.len - 1]; /* constant term, not leading — must normalize to sigma(0)=1 */
    if (sl == 0) {
        p9_free(&r); p9_free(&r_last);
        p9_free(&t); p9_free(&t_last);
        return -1;
    }
    int inv = pdf_inv(sl);
    *sigma_out = p9_mul_scalar(&t, inv);
    *omega_out = p9_mul_scalar(&r, inv);
    p9_free(&r); p9_free(&r_last);
    p9_free(&t); p9_free(&t_last);
    return 0;
}

int rs_decode_pdf417(int *received, int len, int num_ec) {
    P9 recv = p9_new(received, len);

    /* Syndromes: S_i = recv(alpha^i) for i = 0..numEC-1 */
    int *synd = (int *)malloc(sizeof(int) * (size_t)num_ec);
    if (!synd) { p9_free(&recv); return -1; }

    bool all_zero = true;
    for (int i = 0; i < num_ec; i++) {
        int alpha_i = pdf_pow(PDF_ALPHA, i);
        int eval = p9_eval(&recv, alpha_i);
        synd[num_ec - 1 - i] = eval;
        if (eval != 0) all_zero = false;
    }
    p9_free(&recv);

    if (all_zero) { free(synd); return 0; }

    P9 syndrome = p9_new(synd, num_ec);
    free(synd);

    P9 sigma, omega;
    if (run_euclidean_929(num_ec, &syndrome, &sigma, &omega) != 0) {
        p9_free(&syndrome);
        return -1;
    }
    p9_free(&syndrome);

    /* Chien search */
    int num_errors = p9_degree(&sigma);
    int *locations = (int *)malloc(sizeof(int) * (size_t)num_errors);
    int found = 0;
    for (int i = 1; i < PDF_MOD && found < num_errors; i++) {
        if (p9_eval(&sigma, i) == 0)
            locations[found++] = pdf_inv(i);
    }
    if (found != num_errors) {
        free(locations); p9_free(&sigma); p9_free(&omega);
        return -1;
    }

    /* Forney: compute error magnitudes and apply corrections */
    for (int i = 0; i < num_errors; i++) {
        int xi_inv = pdf_inv(locations[i]);
        int omega_val = p9_eval(&omega, xi_inv);

        int denom = 1;
        for (int j = 0; j < num_errors; j++) {
            if (j == i) continue;
            denom = pdf_mul(denom, pdf_mod(1 - pdf_mul(locations[j], xi_inv)));
        }
        if (denom == 0) {
            free(locations); p9_free(&sigma); p9_free(&omega);
            return -1;
        }

        int mag = pdf_mul(omega_val, pdf_inv(denom));
        /* gen_base=0, no xi_inv multiplication needed */

        /* Find position: locations[i] = alpha^pos, solve for pos */
        int loc = locations[i];
        int pos = -1;
        {
            int pw = 1;
            for (int k = 0; k < PDF_MOD - 1; k++) {
                if (pw == loc) { pos = k; break; }
                pw = pdf_mul(pw, PDF_ALPHA);
            }
        }
        if (pos < 0 || len - 1 - pos < 0 || len - 1 - pos >= len) {
            free(locations); p9_free(&sigma); p9_free(&omega);
            return -1;
        }
        received[len - 1 - pos] = pdf_mod(received[len - 1 - pos] - mag);
    }

    free(locations);
    p9_free(&sigma);
    p9_free(&omega);
    return 0;
}
