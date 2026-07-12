#include "h2.h"
#include "h2_sqlite.h"
#include <time.h>
#include <pthread.h>
#include <errno.h>
#include <sys/stat.h>

#define NUM_SIZE_BUCKETS 8
static const char *bucket_labels[NUM_SIZE_BUCKETS] = {
    "0-16", "17-32", "33-64", "65-128", "129-256", "257-512", "513-1024", "1025+"
};

typedef enum {
    TXN_STOCK_LEVEL = 0,
    TXN_ORDER_STATUS_BY_NAME,
    TXN_ORDER_STATUS_BY_ID,
    TXN_PAYMENT_BY_NAME,
    TXN_PAYMENT_BY_ID,
    TXN_DELIVERY_SCHEDULE,
    TXN_NEW_ORDER,
    TXN_NEW_ORDER_ROLLBACK,
} TxnType;

static TxnType select_txn_type(TpccRng *rng)
{
    int r = rng_oe_random_int(rng, 1, 1000);
    if (r <= 40) return TXN_STOCK_LEVEL;
    if (r <= 64) return TXN_ORDER_STATUS_BY_NAME;
    if (r <= 80) return TXN_ORDER_STATUS_BY_ID;
    if (r <= 338) return TXN_PAYMENT_BY_NAME;
    if (r <= 510) return TXN_PAYMENT_BY_ID;
    if (r <= 550) return TXN_DELIVERY_SCHEDULE;
    if (r <= 995) return TXN_NEW_ORDER;
    return TXN_NEW_ORDER_ROLLBACK;
}

/* ── Thread context for multi-threaded TPC-C ─────────────────────── */

typedef struct {
    Database       *db;
    TpccRng         rng;
    WorkloadStats   stats;
    int32_t         txn_start;    /* first txn id for this thread */
    int32_t         txn_count;    /* number of txns to execute */
    int             thread_id;
    const char     *output_dir;
    int64_t         seed_base;
} H2ThreadCtx;

static void *h2_worker(void *arg)
{
    H2ThreadCtx *ctx = (H2ThreadCtx *)arg;
    FILE *out_fp = NULL;
    if (ctx->output_dir) {
        char path[512];
        snprintf(path, sizeof(path), "%s/h2.out%d", ctx->output_dir, ctx->thread_id);
        out_fp = fopen(path, "w");
        if (out_fp) fprintf(out_fp, "txn_id\ttxn_type\tresult\n");
    }

    for (int32_t t = 0; t < ctx->txn_count; t++) {
        int32_t txn_id = ctx->txn_start + t;
        rng_init(&ctx->rng, ctx->seed_base + (int64_t)txn_id * TPCC_DACAPO_SEED_STEP);
        TxnType type = select_txn_type(&ctx->rng);

        pthread_mutex_lock(&ctx->db->txn_lock);
        switch (type) {
        case TXN_STOCK_LEVEL: {
            StockLevelResult r = txn_stock_level(ctx->db, &ctx->rng, &ctx->stats);
            pthread_mutex_unlock(&ctx->db->txn_lock);
            if (out_fp) fprintf(out_fp, "%d\tstock_level\t%d\n",
                txn_id, r.low_stock_count);
            break;
        }
        case TXN_ORDER_STATUS_BY_NAME: {
            OrderStatusResult r = txn_order_status_mode(ctx->db, &ctx->rng, &ctx->stats, 1);
            pthread_mutex_unlock(&ctx->db->txn_lock);
            if (out_fp) fprintf(out_fp, "%d\torder_status_by_name\t%d,%d,%d\n",
                txn_id, r.c_id, r.o_id, r.ol_count);
            break;
        }
        case TXN_ORDER_STATUS_BY_ID: {
            OrderStatusResult r = txn_order_status_mode(ctx->db, &ctx->rng, &ctx->stats, 0);
            pthread_mutex_unlock(&ctx->db->txn_lock);
            if (out_fp) fprintf(out_fp, "%d\torder_status_by_id\t%d,%d,%d\n",
                txn_id, r.c_id, r.o_id, r.ol_count);
            break;
        }
        case TXN_PAYMENT_BY_NAME: {
            PaymentResult r = txn_payment_mode(ctx->db, &ctx->rng, &ctx->stats, 1);
            pthread_mutex_unlock(&ctx->db->txn_lock);
            if (out_fp) fprintf(out_fp, "%d\tpayment_by_name\t%d,%.6f\n",
                txn_id, r.c_id, r.new_balance);
            break;
        }
        case TXN_PAYMENT_BY_ID: {
            PaymentResult r = txn_payment_mode(ctx->db, &ctx->rng, &ctx->stats, 0);
            pthread_mutex_unlock(&ctx->db->txn_lock);
            if (out_fp) fprintf(out_fp, "%d\tpayment_by_id\t%d,%.6f\n",
                txn_id, r.c_id, r.new_balance);
            break;
        }
        case TXN_DELIVERY_SCHEDULE: {
            DeliveryResult r = txn_delivery_schedule(ctx->db, &ctx->rng, &ctx->stats);
            pthread_mutex_unlock(&ctx->db->txn_lock);
            if (out_fp) fprintf(out_fp, "%d\tdelivery_schedule\t%d\n",
                txn_id, r.delivered_count);
            break;
        }
        case TXN_NEW_ORDER: {
            NewOrderResult r = txn_new_order_forced(ctx->db, &ctx->rng, &ctx->stats, 0);
            pthread_mutex_unlock(&ctx->db->txn_lock);
            if (out_fp) fprintf(out_fp, "%d\tnew_order\t%d,%d,%.2f,%d\n",
                txn_id, r.o_id, r.ol_count, r.total_amount, r.rollback);
            break;
        }
        case TXN_NEW_ORDER_ROLLBACK: {
            NewOrderResult r = txn_new_order_forced(ctx->db, &ctx->rng, &ctx->stats, 1);
            pthread_mutex_unlock(&ctx->db->txn_lock);
            if (out_fp) fprintf(out_fp, "%d\tnew_order_rollback\t%d,%d,%.2f,%d\n",
                txn_id, r.o_id, r.ol_count, r.total_amount, r.rollback);
            break;
        }
        }
    }
    if (out_fp) fclose(out_fp);
    return NULL;
}

static int mkdir_p(const char *path)
{
    char buf[512];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(buf)) {
        errno = ENAMETOOLONG;
        return -1;
    }

    memcpy(buf, path, len + 1);
    for (size_t i = 1; i < len; i++) {
        if (buf[i] == '/') {
            buf[i] = '\0';
            if (mkdir(buf, 0755) != 0 && errno != EEXIST)
                return -1;
            buf[i] = '/';
        }
    }
    if (mkdir(buf, 0755) != 0 && errno != EEXIST)
        return -1;
    return 0;
}

static void usage(const char *prog)
{
    fprintf(stderr, "Usage: %s -s <size> [options]\n", prog);
    fprintf(stderr, "\nSize presets:\n");
    fprintf(stderr, "  small    2 warehouses, 400 transactions\n");
    fprintf(stderr, "  default  16 warehouses, 100000 transactions\n");
    fprintf(stderr, "  large    128 warehouses, 2500000 transactions\n");
    fprintf(stderr, "\nOptions:\n");
    fprintf(stderr, "  -n <N>                 Number of iterations (default: 1)\n");
    fprintf(stderr, "  -t <N>                 Number of threads (default: 1)\n");
    fprintf(stderr, "  --seed <N>             RNG seed base (default: DaCapo H2 seed)\n");
    fprintf(stderr, "  --warehouses <N>       Override warehouse count\n");
    fprintf(stderr, "  --transactions <N>     Override transaction count\n");
    fprintf(stderr, "  --engine <sqlite|btree> Database engine (default: sqlite)\n");
    fprintf(stderr, "  --output <dir>         Write transaction results to dir/\n");
    fprintf(stderr, "  --workload-stats <f>   Write workload stats JSON\n");
    fprintf(stderr, "  --state-stats <f>      Write deterministic table summary JSON\n");
    fprintf(stderr, "  --alloc-stats          Print allocation statistics\n");
}

int main(int argc, char **argv)
{
    const char *size_name = NULL;
    const char *output_dir = NULL;
    const char *workload_stats_path = NULL;
    const char *state_stats_path = NULL;
    const char *engine = "sqlite";
    int num_iterations = 1;
    int num_threads = 1;
    int64_t seed = TPCC_DACAPO_SEED;
    int32_t warehouses = 0, transactions = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(argv[0]); return 0;
        } else if (strcmp(argv[i], "-s") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -s requires a size\n"); return 1; }
            size_name = argv[i];
        } else if (strcmp(argv[i], "-n") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -n requires a number\n"); return 1; }
            num_iterations = atoi(argv[i]);
        } else if (strcmp(argv[i], "-t") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -t requires a number\n"); return 1; }
            num_threads = atoi(argv[i]);
        } else if (strcmp(argv[i], "--seed") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --seed requires a number\n"); return 1; }
            seed = atoll(argv[i]);
        } else if (strcmp(argv[i], "--warehouses") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --warehouses requires a number\n"); return 1; }
            warehouses = atoi(argv[i]);
        } else if (strcmp(argv[i], "--transactions") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --transactions requires a number\n"); return 1; }
            transactions = atoi(argv[i]);
        } else if (strcmp(argv[i], "--engine") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --engine requires sqlite or btree\n"); return 1; }
            engine = argv[i];
        } else if (strcmp(argv[i], "--output") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --output requires a path\n"); return 1; }
            output_dir = argv[i];
        } else if (strcmp(argv[i], "--workload-stats") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --workload-stats requires a path\n"); return 1; }
            workload_stats_path = argv[i];
            track_allocs = 1;
        } else if (strcmp(argv[i], "--state-stats") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --state-stats requires a path\n"); return 1; }
            state_stats_path = argv[i];
        } else if (strcmp(argv[i], "--alloc-stats") == 0) {
            track_allocs = 1;
        } else {
            fprintf(stderr, "ERROR: unknown argument '%s'\n", argv[i]);
            usage(argv[0]); return 1;
        }
    }

    if (num_threads < 1) {
        fprintf(stderr, "ERROR: -t must be >= 1\n");
        return 1;
    }

    if (size_name) {
        if (strcmp(size_name, "small") == 0) {
            if (!warehouses) warehouses = 2;
            if (!transactions) transactions = 400;
        } else if (strcmp(size_name, "default") == 0) {
            if (!warehouses) warehouses = 16;
            if (!transactions) transactions = 100000;
        } else if (strcmp(size_name, "large") == 0) {
            if (!warehouses) warehouses = 128;
            if (!transactions) transactions = 2500000;
        } else {
            fprintf(stderr, "ERROR: unknown size '%s'\n", size_name);
            return 1;
        }
    } else {
        if (!warehouses) warehouses = 2;
        if (!transactions) transactions = 400;
    }

    const char *display_name = size_name ? size_name : "custom";
    printf("TPCC configuration: scale: %d, terminals: %d, transactions: %d\n",
           warehouses, num_threads, transactions);

    if (strcmp(engine, "sqlite") == 0) {
        return h2_sqlite_run(display_name, warehouses, transactions, num_threads,
                             num_iterations, seed, output_dir, workload_stats_path,
                             state_stats_path);
    }
    if (strcmp(engine, "btree") != 0) {
        fprintf(stderr, "ERROR: unknown engine '%s'\n", engine);
        return 1;
    }
    if (state_stats_path) {
        fprintf(stderr, "ERROR: --state-stats is only supported by --engine sqlite\n");
        return 1;
    }

    TpccRng pop_rng;
    rng_init(&pop_rng, seed);

    printf("Preparing the H2 database...\n");
    struct timespec t_start, t_end;
    clock_gettime(CLOCK_MONOTONIC, &t_start);
    Database *db = db_create(warehouses, &pop_rng);
    clock_gettime(CLOCK_MONOTONIC, &t_end);
    double pop_time = (double)(t_end.tv_sec - t_start.tv_sec) +
                      (double)(t_end.tv_nsec - t_start.tv_nsec) / 1e9;
    printf("Database populated in %.3f seconds\n", pop_time);

    struct timespec t_total_start, t_total_end;
    clock_gettime(CLOCK_MONOTONIC, &t_total_start);

    for (int iter = 0; iter < num_iterations; iter++) {
        if (output_dir && mkdir_p(output_dir) != 0) {
            fprintf(stderr, "ERROR: could not create output dir '%s': %s\n",
                    output_dir, strerror(errno));
            return 1;
        }

        struct timespec iter_start, iter_end;
        clock_gettime(CLOCK_MONOTONIC, &iter_start);

        printf("===== C h2 %s starting =====\n", display_name);
        printf("Starting %d requests with %d thread(s)...\n", transactions, num_threads);

        /* Set up per-thread contexts */
        H2ThreadCtx *tctxs = calloc((size_t)num_threads, sizeof(H2ThreadCtx));
        int32_t txns_per = transactions / num_threads;
        int32_t remainder = transactions % num_threads;
        int32_t offset = 0;
        for (int i = 0; i < num_threads; i++) {
            tctxs[i].db = db;
            rng_init(&tctxs[i].rng, seed + 1000 + iter * 100 + i);
            memset(&tctxs[i].stats, 0, sizeof(WorkloadStats));
            tctxs[i].txn_count = txns_per + (i < remainder ? 1 : 0);
            tctxs[i].txn_start = offset;
            tctxs[i].thread_id = i;
            tctxs[i].output_dir = output_dir;
            tctxs[i].seed_base = seed + (int64_t)iter * transactions * TPCC_DACAPO_SEED_STEP;
            offset += tctxs[i].txn_count;
        }

        if (num_threads == 1) {
            /* Single-threaded: run inline (no pthread overhead) */
            h2_worker(&tctxs[0]);
        } else {
            pthread_t *threads = calloc((size_t)num_threads, sizeof(pthread_t));
            for (int i = 0; i < num_threads; i++)
                pthread_create(&threads[i], NULL, h2_worker, &tctxs[i]);
            for (int i = 0; i < num_threads; i++)
                pthread_join(threads[i], NULL);
            free(threads);
        }

        /* Aggregate stats from all threads */
        WorkloadStats stats = {0};
        for (int i = 0; i < num_threads; i++) {
            stats.txn_new_order += tctxs[i].stats.txn_new_order;
            stats.txn_payment += tctxs[i].stats.txn_payment;
            stats.txn_order_status += tctxs[i].stats.txn_order_status;
            stats.txn_delivery += tctxs[i].stats.txn_delivery;
            stats.txn_stock_level += tctxs[i].stats.txn_stock_level;
            stats.txn_order_status_by_name += tctxs[i].stats.txn_order_status_by_name;
            stats.txn_order_status_by_id += tctxs[i].stats.txn_order_status_by_id;
            stats.txn_payment_by_name += tctxs[i].stats.txn_payment_by_name;
            stats.txn_payment_by_id += tctxs[i].stats.txn_payment_by_id;
            stats.txn_delivery_schedule += tctxs[i].stats.txn_delivery_schedule;
            stats.txn_new_order_normal += tctxs[i].stats.txn_new_order_normal;
            stats.txn_new_order_rollback += tctxs[i].stats.txn_new_order_rollback;
            stats.rows_inserted += tctxs[i].stats.rows_inserted;
            stats.rows_updated += tctxs[i].stats.rows_updated;
            stats.rows_deleted += tctxs[i].stats.rows_deleted;
            stats.new_order_rollbacks += tctxs[i].stats.new_order_rollbacks;
        }
        free(tctxs);

        clock_gettime(CLOCK_MONOTONIC, &iter_end);
        double elapsed = (double)(iter_end.tv_sec - iter_start.tv_sec) +
                         (double)(iter_end.tv_nsec - iter_start.tv_nsec) / 1e9;
        long elapsed_msec = (long)(elapsed * 1000);

        long total_txns = stats.txn_new_order + stats.txn_payment +
                          stats.txn_order_status + stats.txn_delivery + stats.txn_stock_level;

        printf("Completed requests\n");
        printf("\tStock level .............  %7ld (%4.1f%%)\n",
               stats.txn_stock_level, 100.0 * (double)stats.txn_stock_level / (double)total_txns);
        printf("\tOrder status by name ....  %7ld (%4.1f%%)\n",
               stats.txn_order_status_by_name, 100.0 * (double)stats.txn_order_status_by_name / (double)total_txns);
        printf("\tOrder status by ID ......  %7ld (%4.1f%%)\n",
               stats.txn_order_status_by_id, 100.0 * (double)stats.txn_order_status_by_id / (double)total_txns);
        printf("\tOrder status total ......  %7ld (%4.1f%%)\n",
               stats.txn_order_status, 100.0 * (double)stats.txn_order_status / (double)total_txns);
        printf("\tPayment by name .........  %7ld (%4.1f%%)\n",
               stats.txn_payment_by_name, 100.0 * (double)stats.txn_payment_by_name / (double)total_txns);
        printf("\tPayment by ID ...........  %7ld (%4.1f%%)\n",
               stats.txn_payment_by_id, 100.0 * (double)stats.txn_payment_by_id / (double)total_txns);
        printf("\tPayment total ...........  %7ld (%4.1f%%)\n",
               stats.txn_payment, 100.0 * (double)stats.txn_payment / (double)total_txns);
        printf("\tDelivery schedule .......  %7ld (%4.1f%%)\n",
               stats.txn_delivery_schedule, 100.0 * (double)stats.txn_delivery_schedule / (double)total_txns);
        printf("\tNew order ...............  %7ld (%4.1f%%)\n",
               stats.txn_new_order_normal, 100.0 * (double)stats.txn_new_order_normal / (double)total_txns);
        printf("\tNew order rollback ......  %7ld (%4.1f%%)\n",
               stats.txn_new_order_rollback, 100.0 * (double)stats.txn_new_order_rollback / (double)total_txns);
        printf("\tNew order total .........  %7ld (%4.1f%%)\n",
               stats.txn_new_order, 100.0 * (double)stats.txn_new_order / (double)total_txns);
        printf("===== C h2 %s PASSED in %ld msec =====\n", display_name, elapsed_msec);

        if (workload_stats_path) {
            FILE *jf = fopen(workload_stats_path, "w");
            if (jf) {
                fprintf(jf, "{\n");
                fprintf(jf, "  \"benchmark\": \"h2\",\n");
                fprintf(jf, "  \"language\": \"c\",\n");
                fprintf(jf, "  \"counters\": {\n");
                fprintf(jf, "    \"transactions_executed\": %ld,\n", total_txns);
                fprintf(jf, "    \"new_orders\": %ld,\n", stats.txn_new_order);
                fprintf(jf, "    \"new_order_normal\": %ld,\n", stats.txn_new_order_normal);
                fprintf(jf, "    \"new_order_rollback\": %ld,\n", stats.txn_new_order_rollback);
                fprintf(jf, "    \"payments\": %ld,\n", stats.txn_payment);
                fprintf(jf, "    \"payment_by_name\": %ld,\n", stats.txn_payment_by_name);
                fprintf(jf, "    \"payment_by_id\": %ld,\n", stats.txn_payment_by_id);
                fprintf(jf, "    \"order_status\": %ld,\n", stats.txn_order_status);
                fprintf(jf, "    \"order_status_by_name\": %ld,\n", stats.txn_order_status_by_name);
                fprintf(jf, "    \"order_status_by_id\": %ld,\n", stats.txn_order_status_by_id);
                fprintf(jf, "    \"deliveries\": %ld,\n", stats.txn_delivery);
                fprintf(jf, "    \"delivery_schedule\": %ld,\n", stats.txn_delivery_schedule);
                fprintf(jf, "    \"stock_levels\": %ld,\n", stats.txn_stock_level);
                fprintf(jf, "    \"new_order_rollbacks\": %ld,\n", stats.new_order_rollbacks);
                fprintf(jf, "    \"rows_inserted\": %ld,\n", stats.rows_inserted);
                fprintf(jf, "    \"rows_updated\": %ld,\n", stats.rows_updated);
                fprintf(jf, "    \"rows_deleted\": %ld\n", stats.rows_deleted);
                fprintf(jf, "  },\n");
                fprintf(jf, "  \"allocation\": {\n");
                fprintf(jf, "    \"total_allocs\": %ld,\n", alloc_count);
                fprintf(jf, "    \"total_bytes\": %ld,\n", alloc_bytes);
                fprintf(jf, "    \"total_frees\": %ld,\n", free_count);
                fprintf(jf, "    \"size_distribution\": {\n");
                fprintf(jf, "      \"0-16\": %ld,\n", alloc_by_bucket[0]);
                fprintf(jf, "      \"17-64\": %ld,\n", alloc_by_bucket[1] + alloc_by_bucket[2]);
                fprintf(jf, "      \"65-256\": %ld,\n", alloc_by_bucket[3] + alloc_by_bucket[4]);
                fprintf(jf, "      \"257+\": %ld\n", alloc_by_bucket[5] + alloc_by_bucket[6] + alloc_by_bucket[7]);
                fprintf(jf, "    }\n");
                fprintf(jf, "  }\n");
                fprintf(jf, "}\n");
                fclose(jf);
            }
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &t_total_end);

    if (track_allocs) {
        printf("\nAllocation Statistics:\n");
        printf("  malloc calls: %ld\n", alloc_count);
        printf("  free calls:   %ld\n", free_count);
        printf("  total bytes:  %ld (%.2f MB)\n",
               alloc_bytes, (double)alloc_bytes / (1024 * 1024));
        printf("  Size distribution:\n");
        for (int i = 0; i < NUM_SIZE_BUCKETS; i++) {
            if (alloc_by_bucket[i] > 0)
                printf("    %8s bytes: %ld allocations\n",
                       bucket_labels[i], alloc_by_bucket[i]);
        }
    }

    db_destroy(db);
    return 0;
}
