#include "thread_pool.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

static _Atomic int64_t  visit_count;
static _Atomic int64_t  visit_sum;
static int *seen;

static void worker(int64_t lo, int64_t hi, int tid, void *user) {
    (void)tid; (void)user;
    for (int64_t v = lo; v < hi; v++) {
        atomic_fetch_add(&visit_count, 1);
        atomic_fetch_add(&visit_sum, v);
        if (__atomic_fetch_add(&seen[v], 1, __ATOMIC_RELAXED) != 0) {
            fprintf(stderr, "DOUBLE-CLAIM at %lld\n", (long long)v);
            exit(1);
        }
    }
}

int main(void) {
    const int64_t N = 100000;
    seen = calloc(N, sizeof(int));
    ThreadPool *p = pool_create(4);

    atomic_store(&visit_count, 0);
    atomic_store(&visit_sum, 0);
    pool_run_chunked(p, 0, N, 64, worker, NULL);

    int64_t expected_sum = N * (N - 1) / 2;
    if (atomic_load(&visit_count) != N) {
        fprintf(stderr, "visit_count=%lld expected %lld\n",
                (long long)atomic_load(&visit_count), (long long)N);
        return 1;
    }
    if (atomic_load(&visit_sum) != expected_sum) {
        fprintf(stderr, "visit_sum=%lld expected %lld\n",
                (long long)atomic_load(&visit_sum), (long long)expected_sum);
        return 1;
    }
    for (int64_t v = 0; v < N; v++) {
        if (seen[v] != 1) { fprintf(stderr, "missed %lld\n", (long long)v); return 1; }
    }

    atomic_store(&visit_count, 0);
    atomic_store(&visit_sum, 0);
    for (int64_t v = 0; v < N; v++) seen[v] = 0;
    pool_run_chunked(p, 0, N, 7, worker, NULL);
    if (atomic_load(&visit_count) != N) { fprintf(stderr, "second batch wrong count\n"); return 1; }

    pool_destroy(p);
    free(seen);
    printf("thread_pool: visited %lld vertices, no double-claims, sum correct\n", (long long)N);
    return 0;
}
