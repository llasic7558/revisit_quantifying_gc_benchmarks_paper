// Transactions.hpp — verbatim translation of c-h2/h2_sqlite.c:313-608
// (find_customer_by_name, sql_txn_new_order, sql_txn_payment,
// sql_txn_order_status, sql_txn_delivery_schedule, sql_txn_stock_level)
// into the cpp_h2 Db/Stmt wrappers.
#ifndef CPP_H2_TRANSACTIONS_HPP
#define CPP_H2_TRANSACTIONS_HPP
#include "Sqlite.hpp"
#include "Tpcc.hpp"

namespace cpp_h2 {

int32_t find_customer_by_name(Db& db, int32_t w_id, int32_t d_id, const char* last);

NewOrderResult txn_new_order(Db& db, int32_t warehouses, Rng& rng, WorkloadStats& stats, int force_rollback);
PaymentResult txn_payment(Db& db, int32_t warehouses, Rng& rng, WorkloadStats& stats, int by_name);
OrderStatusResult txn_order_status(Db& db, int32_t warehouses, Rng& rng, WorkloadStats& stats, int by_name);
DeliveryResult txn_delivery_schedule(Db& db, int32_t warehouses, Rng& rng, WorkloadStats& stats);
StockLevelResult txn_stock_level(Db& db, int32_t warehouses, Rng& rng, WorkloadStats& stats);

}  // namespace cpp_h2
#endif
