/*
 * test_reed_solomon_main.c -- Tests for Reed-Solomon error correction.
 *
 * Tests cover:
 *  1. GF(256) field arithmetic: multiply/inverse identity
 *  2. exp(log(x)) == x roundtrip
 *  3. RS decode with no errors
 *  4. RS decode with correctable errors
 *  5. RS decode with too many errors
 *  6. Data Matrix field (primitive=0x12D)
 */

#include "zxing.h"
#include <assert.h>

static int tests_run = 0, tests_passed = 0;
#define TEST(name) do { tests_run++; printf("  %-50s ", #name); } while(0)
#define PASS() do { tests_passed++; printf("PASS\n"); } while(0)

/* ── Helper: systematic RS encoder for testing ───────────────────── */

/*
 * Encode data[0..data_len-1] into codeword[0..data_len+num_ec-1].
 * Data occupies the first data_len positions, parity the last num_ec.
 *
 * Generator polynomial: prod_{i=0}^{num_ec-1} (x - alpha^(genBase+i))
 */
static void rs_encode(const GaloisField *gf, const int *data, int data_len,
                      int num_ec, int *codeword) {
    /* Build generator polynomial */
    int gen_len = 1;
    int *gen = (int *)calloc((size_t)(num_ec + 1), sizeof(int));
    gen[0] = 1;

    for (int i = 0; i < num_ec; i++) {
        int root = gf_exp(gf, gf->gen_base + i);
        int new_len = gen_len + 1;
        int *new_gen = (int *)calloc((size_t)new_len, sizeof(int));
        for (int j = 0; j < gen_len; j++) {
            new_gen[j] ^= gen[j];                                 /* x * gen[j] */
            new_gen[j + 1] ^= gf_multiply(gf, gen[j], root);     /* root * gen[j] */
        }
        free(gen);
        gen = new_gen;
        gen_len = new_len;
    }

    /* info = data polynomial shifted left by num_ec positions (data * x^num_ec) */
    int total_len = data_len + num_ec;
    int *info = (int *)calloc((size_t)total_len, sizeof(int));
    memcpy(info, data, sizeof(int) * (size_t)data_len);

    /* Polynomial long division: info / gen => remainder is parity */
    for (int i = 0; i < data_len; i++) {
        int coeff = info[i];
        if (coeff != 0) {
            for (int j = 1; j < gen_len; j++)
                info[i + j] ^= gf_multiply(gf, gen[j], coeff);
        }
    }

    /* Codeword = data || parity(remainder) */
    memcpy(codeword, data, sizeof(int) * (size_t)data_len);
    for (int i = 0; i < num_ec; i++)
        codeword[data_len + i] = info[data_len + i];

    free(info);
    free(gen);
}

/* ── Test 1: a * inverse(a) == 1 for all nonzero elements ───────── */

static void test_gf256_mul_inverse(void) {
    TEST(gf256_mul_inverse);
    GaloisField *gf = gf_qr_code();
    for (int a = 1; a < 256; a++) {
        int inv = gf_inverse(gf, a);
        int product = gf_multiply(gf, a, inv);
        assert(product == 1);
    }
    PASS();
}

/* ── Test 2: exp(log(x)) == x roundtrip ─────────────────────────── */

static void test_gf256_exp_log_roundtrip(void) {
    TEST(gf256_exp_log_roundtrip);
    GaloisField *gf = gf_qr_code();
    for (int x = 1; x < 256; x++) {
        int l = gf_log(gf, x);
        int e = gf_exp(gf, l);
        assert(e == x);
    }
    PASS();
}

/* ── Test 3: RS decode with no errors (data unchanged, returns 0) ── */

static void test_rs_no_errors(void) {
    TEST(rs_decode_no_errors);
    GaloisField *gf = gf_qr_code();

    int data[] = {0x10, 0x20, 0x0C, 0x56, 0x61, 0x80, 0xEC, 0x11, 0xEC, 0x11};
    int data_len = 10;
    int num_ec = 10;
    int total_len = data_len + num_ec;
    int *codeword = (int *)calloc((size_t)total_len, sizeof(int));

    rs_encode(gf, data, data_len, num_ec, codeword);

    int *original = (int *)malloc(sizeof(int) * (size_t)total_len);
    memcpy(original, codeword, sizeof(int) * (size_t)total_len);

    int result = rs_decode(gf, codeword, total_len, num_ec);
    assert(result == 0);

    for (int i = 0; i < total_len; i++)
        assert(codeword[i] == original[i]);

    free(codeword);
    free(original);
    PASS();
}

/* ── Test 4: RS decode with correctable errors (3 of max 5) ──────── */

static void test_rs_correctable_errors(void) {
    TEST(rs_decode_correctable_errors);
    GaloisField *gf = gf_qr_code();

    int data[] = {0x10, 0x20, 0x0C, 0x56, 0x61, 0x80, 0xEC, 0x11, 0xEC, 0x11};
    int data_len = 10;
    int num_ec = 10;
    int total_len = data_len + num_ec;
    int *codeword = (int *)calloc((size_t)total_len, sizeof(int));

    rs_encode(gf, data, data_len, num_ec, codeword);

    int *original = (int *)malloc(sizeof(int) * (size_t)total_len);
    memcpy(original, codeword, sizeof(int) * (size_t)total_len);

    /* Inject 3 errors (max correctable = num_ec/2 = 5) */
    codeword[0] ^= 0x55;
    codeword[3] ^= 0xAA;
    codeword[7] ^= 0x33;

    int result = rs_decode(gf, codeword, total_len, num_ec);
    assert(result == 0);

    for (int i = 0; i < total_len; i++)
        assert(codeword[i] == original[i]);

    free(codeword);
    free(original);
    PASS();
}

/* ── Test 4b: RS decode with max correctable errors (5 of 5) ─────── */

static void test_rs_max_correctable(void) {
    TEST(rs_decode_max_correctable);
    GaloisField *gf = gf_qr_code();

    int data[] = {0x40, 0x48, 0x65, 0x6C, 0x6C, 0x6F};
    int data_len = 6;
    int num_ec = 10;
    int total_len = data_len + num_ec;
    int *codeword = (int *)calloc((size_t)total_len, sizeof(int));

    rs_encode(gf, data, data_len, num_ec, codeword);

    int *original = (int *)malloc(sizeof(int) * (size_t)total_len);
    memcpy(original, codeword, sizeof(int) * (size_t)total_len);

    /* Inject exactly 5 errors at spread-out positions */
    codeword[0]  ^= 0x01;
    codeword[2]  ^= 0x02;
    codeword[5]  ^= 0x04;
    codeword[9]  ^= 0x08;
    codeword[14] ^= 0x10;

    int result = rs_decode(gf, codeword, total_len, num_ec);
    assert(result == 0);

    for (int i = 0; i < total_len; i++)
        assert(codeword[i] == original[i]);

    free(codeword);
    free(original);
    PASS();
}

/* ── Test 5: RS decode with too many errors (returns -1) ─────────── */

static void test_rs_too_many_errors(void) {
    TEST(rs_decode_too_many_errors);
    GaloisField *gf = gf_qr_code();

    int data[] = {0x10, 0x20, 0x0C, 0x56, 0x61, 0x80, 0xEC, 0x11, 0xEC, 0x11};
    int data_len = 10;
    int num_ec = 10;
    int total_len = data_len + num_ec;
    int *codeword = (int *)calloc((size_t)total_len, sizeof(int));

    rs_encode(gf, data, data_len, num_ec, codeword);

    /* Inject 6 errors (max correctable = 5) */
    codeword[0]  ^= 0x55;
    codeword[1]  ^= 0xAA;
    codeword[3]  ^= 0x33;
    codeword[5]  ^= 0xCC;
    codeword[8]  ^= 0x0F;
    codeword[12] ^= 0xF0;

    int result = rs_decode(gf, codeword, total_len, num_ec);
    assert(result == -1);

    free(codeword);
    PASS();
}

/* ── Test 6: Data Matrix field arithmetic ────────────────────────── */

static void test_datamatrix_field(void) {
    TEST(datamatrix_field_arithmetic);
    GaloisField *gf = gf_data_matrix();

    assert(gf->size == 256);
    assert(gf->primitive == 0x12D);
    assert(gf->gen_base == 1);

    assert(gf_exp(gf, 0) == 1);

    for (int a = 1; a < 256; a++) {
        int inv = gf_inverse(gf, a);
        assert(gf_multiply(gf, a, inv) == 1);
    }

    for (int x = 1; x < 256; x++)
        assert(gf_exp(gf, gf_log(gf, x)) == x);

    PASS();
}

/* ── Test 7: Data Matrix RS decode with errors ───────────────────── */

static void test_datamatrix_rs_decode(void) {
    TEST(datamatrix_rs_decode);
    GaloisField *gf = gf_data_matrix();

    int data[] = {142, 164, 186, 1, 2, 3, 4, 5};
    int data_len = 8;
    int num_ec = 10;
    int total_len = data_len + num_ec;
    int *codeword = (int *)calloc((size_t)total_len, sizeof(int));

    rs_encode(gf, data, data_len, num_ec, codeword);

    int *original = (int *)malloc(sizeof(int) * (size_t)total_len);
    memcpy(original, codeword, sizeof(int) * (size_t)total_len);

    /* 3 errors */
    codeword[1] ^= 0x55;
    codeword[4] ^= 0xAA;
    codeword[10] ^= 0x33;

    int result = rs_decode(gf, codeword, total_len, num_ec);
    assert(result == 0);

    for (int i = 0; i < total_len; i++)
        assert(codeword[i] == original[i]);

    free(codeword);
    free(original);
    PASS();
}

/* ── Test 8: Aztec GF(64) field ──────────────────────────────────── */

static void test_aztec6_field(void) {
    TEST(aztec6_field_arithmetic);
    GaloisField *gf = gf_aztec_data_6();

    assert(gf->size == 64);
    assert(gf->primitive == 0x43);

    for (int a = 1; a < 64; a++) {
        int inv = gf_inverse(gf, a);
        assert(gf_multiply(gf, a, inv) == 1);
    }
    PASS();
}

/* ── Test 9: Single error correction ─────────────────────────────── */

static void test_rs_single_error(void) {
    TEST(rs_decode_single_error);
    GaloisField *gf = gf_qr_code();

    int data[] = {0xAB, 0xCD, 0xEF, 0x01, 0x23};
    int data_len = 5;
    int num_ec = 6;
    int total_len = data_len + num_ec;
    int *codeword = (int *)calloc((size_t)total_len, sizeof(int));

    rs_encode(gf, data, data_len, num_ec, codeword);

    int *original = (int *)malloc(sizeof(int) * (size_t)total_len);
    memcpy(original, codeword, sizeof(int) * (size_t)total_len);

    codeword[2] ^= 0xFF;

    int result = rs_decode(gf, codeword, total_len, num_ec);
    assert(result == 0);

    for (int i = 0; i < total_len; i++)
        assert(codeword[i] == original[i]);

    free(codeword);
    free(original);
    PASS();
}

/* ── Test 10: Error in parity region only ────────────────────────── */

static void test_rs_error_in_parity(void) {
    TEST(rs_decode_error_in_parity);
    GaloisField *gf = gf_qr_code();

    int data[] = {0x01, 0x02, 0x03, 0x04};
    int data_len = 4;
    int num_ec = 8;
    int total_len = data_len + num_ec;
    int *codeword = (int *)calloc((size_t)total_len, sizeof(int));

    rs_encode(gf, data, data_len, num_ec, codeword);

    int *original = (int *)malloc(sizeof(int) * (size_t)total_len);
    memcpy(original, codeword, sizeof(int) * (size_t)total_len);

    codeword[data_len + 0] ^= 0x42;
    codeword[data_len + 3] ^= 0x99;

    int result = rs_decode(gf, codeword, total_len, num_ec);
    assert(result == 0);

    for (int i = 0; i < total_len; i++)
        assert(codeword[i] == original[i]);

    free(codeword);
    free(original);
    PASS();
}

/* ── Test 11: Aztec param field GF(16) ───────────────────────────── */

static void test_aztec_param_field(void) {
    TEST(aztec_param_field_gf16);
    GaloisField *gf = gf_aztec_param();

    assert(gf->size == 16);
    assert(gf->primitive == 0x13);

    for (int a = 1; a < 16; a++) {
        int inv = gf_inverse(gf, a);
        assert(gf_multiply(gf, a, inv) == 1);
        assert(gf_exp(gf, gf_log(gf, a)) == a);
    }
    PASS();
}

/* ── Test 12: Aztec param field GF(16) RS encode/decode round-trip ── */

/*
 * Aztec's mode message is protected by Reed-Solomon over GF(2^4)
 * (AZTEC_PARAM, primitive 0x13, genBase 1). A compact symbol packs
 * 2 data + 5 EC codewords (28-bit mode message), a full symbol 4 data
 * + 6 EC (40-bit). Exercise rs_decode end-to-end on this small field
 * to confirm the Euclidean/Chien/Forney path works below GF(256), since
 * the Aztec detector's extractParameters relies on it.
 */
static void test_aztec_param_rs_roundtrip(void) {
    TEST(aztec_param_rs_roundtrip);
    GaloisField *gf = gf_aztec_param();

    /* Compact mode message shape: 2 data codewords + 5 EC. */
    int data[] = {0x0A, 0x05};
    int data_len = 2;
    int num_ec = 5;
    int total_len = data_len + num_ec;
    int *codeword = (int *)calloc((size_t)total_len, sizeof(int));

    rs_encode(gf, data, data_len, num_ec, codeword);

    int *original = (int *)malloc(sizeof(int) * (size_t)total_len);
    memcpy(original, codeword, sizeof(int) * (size_t)total_len);

    /* No-error decode is a no-op. */
    assert(rs_decode(gf, codeword, total_len, num_ec) == 0);
    for (int i = 0; i < total_len; i++)
        assert(codeword[i] == original[i]);

    /* Inject 2 errors (max correctable = num_ec/2 = 2). */
    codeword[0] ^= 0x07;
    codeword[3] ^= 0x0B;
    assert(rs_decode(gf, codeword, total_len, num_ec) == 0);
    for (int i = 0; i < total_len; i++)
        assert(codeword[i] == original[i]);

    free(codeword);
    free(original);
    PASS();
}

int main(void) {
    printf("=== Reed-Solomon Tests ===\n");
    test_gf256_mul_inverse();
    test_gf256_exp_log_roundtrip();
    test_rs_no_errors();
    test_rs_correctable_errors();
    test_rs_max_correctable();
    test_rs_too_many_errors();
    test_datamatrix_field();
    test_datamatrix_rs_decode();
    test_aztec6_field();
    test_rs_single_error();
    test_rs_error_in_parity();
    test_aztec_param_field();
    test_aztec_param_rs_roundtrip();
    printf("Results: %d/%d passed\n", tests_passed, tests_run);
    return tests_passed == tests_run ? 0 : 1;
}
