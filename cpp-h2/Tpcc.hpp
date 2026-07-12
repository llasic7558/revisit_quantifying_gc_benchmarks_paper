// Tpcc.hpp — TPC-C RNG, constants, and small workload helpers for cpp-h2.
//
// The RNG here is ported verbatim (arithmetic-identical) from c-h2/h2.h
// lines 214-301, which itself matches java.util.Random's 48-bit LCG exactly.
// select_txn_type's cutoffs are ported verbatim from c-h2/h2.c:24-35.
#ifndef CPP_H2_TPCC_HPP
#define CPP_H2_TPCC_HPP

#include <cstdint>
#include <cstring>
#include <string>

namespace cpp_h2 {

/* ── TPC-C RNG (matches java.util.Random exactly) ──────────────── */

inline constexpr uint64_t LCG_A = 0x5DEECE66DULL;
inline constexpr uint64_t LCG_C = 0xBULL;
inline constexpr uint64_t LCG_M = (1ULL << 48) - 1;

struct Rng {
    uint64_t state;
};

inline void rng_init(Rng& rng, int64_t seed) {
    rng.state = (static_cast<uint64_t>(seed) ^ LCG_A) & LCG_M;
}

inline int32_t rng_next(Rng& rng, int32_t bits) {
    rng.state = (LCG_A * rng.state + LCG_C) & LCG_M;
    return static_cast<int32_t>(rng.state >> (48 - bits));
}

inline int32_t rng_next_int(Rng& rng, int32_t bound) {
    if ((bound & (bound - 1)) == 0)
        return static_cast<int32_t>((static_cast<int64_t>(bound) * static_cast<int64_t>(rng_next(rng, 31))) >> 31);
    int32_t bits, val;
    do {
        bits = rng_next(rng, 31);
        val = bits % bound;
    } while (bits - val + (bound - 1) < 0);
    return val;
}

inline double rng_next_double(Rng& rng) {
    int64_t hi = static_cast<int64_t>(rng_next(rng, 26));
    int64_t lo = static_cast<int64_t>(rng_next(rng, 27));
    return static_cast<double>((hi << 27) + lo) / 9007199254740992.0;
}

inline int32_t rng_uniform(Rng& rng, int32_t lo, int32_t hi) {
    return lo + rng_next_int(rng, hi - lo + 1);
}

inline int32_t rng_oe_random_int(Rng& rng, int32_t lo, int32_t hi) {
    double scaled = rng_next_double(rng) * static_cast<double>(hi - lo) + 0.5;
    return lo + static_cast<int32_t>(scaled);
}

inline int32_t rng_oe_nurand8191(Rng& rng) {
    return ((rng_oe_random_int(rng, 0, 8191) |
             rng_oe_random_int(rng, 1, 10000)) +
             rng_oe_random_int(rng, 0, 8191)) % 10000 + 1;
}

inline int32_t rng_oe_nurand1023(Rng& rng) {
    return ((rng_oe_random_int(rng, 0, 1023) |
             rng_oe_random_int(rng, 1, 1000)) +
             rng_oe_random_int(rng, 0, 1023)) % 1000 + 1;
}

inline int32_t rng_oe_nurand255(Rng& rng) {
    return ((rng_oe_random_int(rng, 0, 255) |
             rng_oe_random_int(rng, 0, 999)) +
             rng_oe_random_int(rng, 0, 255)) % 1000;
}

/* ── TPC-C Constants ────────────────────────────────────────────── */

inline constexpr int32_t TPCC_DIST_PER_WAREHOUSE = 10;
inline constexpr int32_t TPCC_CUST_PER_DISTRICT = 3000;
inline constexpr int32_t TPCC_NUM_ITEMS = 100000;
inline constexpr int32_t TPCC_ORD_PER_DISTRICT = 3000;
inline constexpr int32_t TPCC_NEWORD_PER_DISTRICT = 900;
inline constexpr int64_t TPCC_DACAPO_SEED = 897523978813691LL;
inline constexpr int64_t TPCC_DACAPO_SEED_STEP = 100000LL;

/* ── Non-inline random helpers (defined in Tpcc.cpp) ──────────────── */

void rng_random_string(Rng& rng, char* buf, int min_len, int max_len);
void rng_random_zip(Rng& rng, char* buf);

/* ── Last-name syllables (h2.h:291-301) ────────────────────────────── */

inline void tpcc_last_name(int num, char* buf) {
    static const char* S[10] = {"BAR","OUGHT","ABLE","PRI","PRES","ESE","ANTI","CALLY","ATION","EING"};
    buf[0] = '\0';
    std::strcat(buf, S[num / 100]);
    std::strcat(buf, S[(num / 10) % 10]);
    std::strcat(buf, S[num % 10]);
}

/* ── Transaction type selection (h2.c:24-35) ───────────────────────── */

enum class TxnType {
    StockLevel,
    OrderStatusByName,
    OrderStatusById,
    PaymentByName,
    PaymentById,
    DeliverySchedule,
    NewOrder,
    NewOrderRollback
};

inline TxnType select_txn_type(Rng& rng) {
    int r = rng_oe_random_int(rng, 1, 1000);
    if (r <= 40)  return TxnType::StockLevel;
    if (r <= 64)  return TxnType::OrderStatusByName;
    if (r <= 80)  return TxnType::OrderStatusById;
    if (r <= 338) return TxnType::PaymentByName;
    if (r <= 510) return TxnType::PaymentById;
    if (r <= 550) return TxnType::DeliverySchedule;
    if (r <= 995) return TxnType::NewOrder;
    return TxnType::NewOrderRollback;
}

/* ── Transaction result structs (h2.h:328-352) ─────────────────────── */

struct NewOrderResult {
    int32_t o_id;
    int32_t ol_count;
    double total_amount;
    int rollback;
};

struct PaymentResult {
    int32_t c_id;
    double new_balance;
};

struct OrderStatusResult {
    int32_t c_id;
    int32_t o_id;
    int32_t ol_count;
};

struct DeliveryResult {
    int32_t delivered_count;
};

struct StockLevelResult {
    int32_t low_stock_count;
};

/* ── Workload stats (h2.h:356-365) ─────────────────────────────────── */

struct WorkloadStats {
    long txn_new_order = 0;
    long txn_payment = 0;
    long txn_order_status = 0;
    long txn_delivery = 0;
    long txn_stock_level = 0;
    long txn_order_status_by_name = 0;
    long txn_order_status_by_id = 0;
    long txn_payment_by_name = 0;
    long txn_payment_by_id = 0;
    long txn_delivery_schedule = 0;
    long txn_new_order_normal = 0;
    long txn_new_order_rollback = 0;
    long rows_inserted = 0;
    long rows_updated = 0;
    long rows_deleted = 0;
    long new_order_rollbacks = 0;
};

}  // namespace cpp_h2

#endif  // CPP_H2_TPCC_HPP
