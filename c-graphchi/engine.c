#include "engine.h"
#include "alloc_track.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

static ChiVertex *load_window(Shard *shards, int nshards, int interval,
                              int32_t vid_lo, int32_t vid_hi) {
    int32_t span = vid_hi - vid_lo;
    ChiVertex *vs = TRACKED_MALLOC(span * sizeof(ChiVertex));
    for (int32_t i = 0; i < span; i++) {
        vs[i].vertex_id = vid_lo + i;
        vs[i].num_edges = 0;
        vs[i].capacity  = 0;
        vs[i].neighbor  = NULL;
        vs[i].weight    = NULL;
    }
    Shard *home = &shards[interval];
    for (int64_t e = 0; e < home->num_edges; e++) {
        int32_t v = home->dst[e];
        if (v >= vid_lo && v < vid_hi) vs[v - vid_lo].capacity++;
    }
    for (int k = 0; k < nshards; k++) {
        if (k == interval) continue;
        int64_t f, l;
        shard_src_range(&shards[k], vid_lo, vid_hi, &f, &l);
        for (int64_t e = f; e < l; e++) {
            int32_t v = shards[k].src[e];
            if (v >= vid_lo && v < vid_hi) vs[v - vid_lo].capacity++;
        }
    }
    for (int32_t i = 0; i < span; i++) {
        if (vs[i].capacity > 0) {
            vs[i].neighbor = TRACKED_MALLOC(vs[i].capacity * sizeof(int32_t));
            vs[i].weight   = TRACKED_MALLOC(vs[i].capacity * sizeof(float));
        }
    }
    for (int64_t e = 0; e < home->num_edges; e++) {
        int32_t dst_v = home->dst[e];
        if (dst_v >= vid_lo && dst_v < vid_hi) {
            ChiVertex *cv = &vs[dst_v - vid_lo];
            cv->neighbor[cv->num_edges] = home->src[e];
            cv->weight  [cv->num_edges] = home->weight[e];
            cv->num_edges++;
        }
    }
    for (int k = 0; k < nshards; k++) {
        if (k == interval) continue;
        int64_t f, l;
        shard_src_range(&shards[k], vid_lo, vid_hi, &f, &l);
        for (int64_t e = f; e < l; e++) {
            int32_t src_v = shards[k].src[e];
            if (src_v >= vid_lo && src_v < vid_hi) {
                ChiVertex *cv = &vs[src_v - vid_lo];
                cv->neighbor[cv->num_edges] = shards[k].dst[e];
                cv->weight  [cv->num_edges] = shards[k].weight[e];
                cv->num_edges++;
            }
        }
    }
    return vs;
}

static void free_window(ChiVertex *vs, int32_t span) {
    for (int32_t i = 0; i < span; i++) {
        TRACKED_FREE(vs[i].neighbor);
        TRACKED_FREE(vs[i].weight);
    }
    TRACKED_FREE(vs);
}

typedef struct {
    ChiVertex *vs;
    int32_t    vid_lo;
    AlsCtx    *ctx;
} WorkerArg;

static void engine_worker(int64_t lo, int64_t hi, int tid, void *user) {
    (void)tid;
    WorkerArg *w = user;
    for (int64_t i = lo; i < hi; i++) {
        als_update(&w->vs[i - w->vid_lo], w->ctx);
    }
}

static int compute_subintervals(Shard *home, int32_t vid_lo, int32_t vid_hi,
                                int64_t target, int32_t *out_lo, int32_t *out_hi,
                                int max_subintervals) {
    if (target <= 0 || home->num_edges == 0) {
        out_lo[0] = vid_lo; out_hi[0] = vid_hi; return 1;
    }
    int span = vid_hi - vid_lo;
    int64_t *count = calloc(span, sizeof(int64_t));
    for (int64_t e = 0; e < home->num_edges; e++) {
        int32_t d = home->dst[e];
        if (d >= vid_lo && d < vid_hi) count[d - vid_lo]++;
    }
    int n_sub = 0;
    int32_t cur_lo = vid_lo;
    int64_t running = 0;
    for (int i = 0; i < span; i++) {
        running += count[i];
        if (running >= target && n_sub + 1 < max_subintervals) {
            out_lo[n_sub] = cur_lo;
            out_hi[n_sub] = vid_lo + i + 1;
            n_sub++;
            cur_lo = vid_lo + i + 1;
            running = 0;
        }
    }
    out_lo[n_sub] = cur_lo;
    out_hi[n_sub] = vid_hi;
    n_sub++;
    free(count);
    return n_sub;
}

/* --- Async prefetch infrastructure --- */

typedef struct {
    Shard      *shards;
    int         nshards;
    int         interval;
    int32_t     slo, shi;
} PrefetchJob;

typedef struct {
    pthread_t       thread;
    pthread_mutex_t m;
    pthread_cond_t  c_have_job;
    pthread_cond_t  c_have_result;
    int             shutdown;
    int             have_job;
    int             have_result;
    PrefetchJob     job;
    ChiVertex      *result;
} Prefetcher;

static void *prefetch_main(void *arg) {
    Prefetcher *p = arg;
    for (;;) {
        pthread_mutex_lock(&p->m);
        while (!p->shutdown && !p->have_job)
            pthread_cond_wait(&p->c_have_job, &p->m);
        if (p->shutdown) { pthread_mutex_unlock(&p->m); break; }
        PrefetchJob job = p->job;
        p->have_job = 0;
        pthread_mutex_unlock(&p->m);

        ChiVertex *vs = load_window(job.shards, job.nshards, job.interval,
                                    job.slo, job.shi);

        pthread_mutex_lock(&p->m);
        p->result = vs;
        p->have_result = 1;
        pthread_cond_signal(&p->c_have_result);
        pthread_mutex_unlock(&p->m);
    }
    return NULL;
}

static Prefetcher *prefetcher_start(void) {
    Prefetcher *p = calloc(1, sizeof(*p));
    pthread_mutex_init(&p->m, NULL);
    pthread_cond_init(&p->c_have_job, NULL);
    pthread_cond_init(&p->c_have_result, NULL);
    pthread_create(&p->thread, NULL, prefetch_main, p);
    return p;
}

static void prefetcher_request(Prefetcher *p, Shard *shards, int nshards,
                               int interval, int32_t slo, int32_t shi) {
    pthread_mutex_lock(&p->m);
    p->job.shards = shards; p->job.nshards = nshards;
    p->job.interval = interval; p->job.slo = slo; p->job.shi = shi;
    p->have_job = 1;
    pthread_cond_signal(&p->c_have_job);
    pthread_mutex_unlock(&p->m);
}

static ChiVertex *prefetcher_wait(Prefetcher *p) {
    pthread_mutex_lock(&p->m);
    while (!p->have_result) pthread_cond_wait(&p->c_have_result, &p->m);
    ChiVertex *vs = p->result;
    p->have_result = 0;
    p->result = NULL;
    pthread_mutex_unlock(&p->m);
    return vs;
}

static void prefetcher_stop(Prefetcher *p) {
    pthread_mutex_lock(&p->m);
    p->shutdown = 1;
    pthread_cond_broadcast(&p->c_have_job);
    pthread_mutex_unlock(&p->m);
    pthread_join(p->thread, NULL);
    pthread_mutex_destroy(&p->m);
    pthread_cond_destroy(&p->c_have_job);
    pthread_cond_destroy(&p->c_have_result);
    free(p);
}

void engine_run(Shard *shards, int nshards, AlsCtx *ctx,
                ThreadPool *pool, const EngineConfig *cfg) {
    int chunk = cfg->chunk_size > 0 ? cfg->chunk_size : 64;
    int64_t target = cfg->target_subinterval_edges > 0
                       ? cfg->target_subinterval_edges : 1000000;
    int max_subs = 1024;
    int32_t *sub_lo = malloc(max_subs * sizeof(int32_t));
    int32_t *sub_hi = malloc(max_subs * sizeof(int32_t));

    typedef struct { int interval; int32_t slo, shi; } SubJob;
    SubJob *all_subs = NULL;
    int     n_all_subs = 0, cap_all_subs = 0;

    for (int k = 0; k < nshards; k++) {
        int32_t lo = shards[k].vid_lo, hi = shards[k].vid_hi;
        if (hi <= lo) continue;
        int n_sub = compute_subintervals(&shards[k], lo, hi, target,
                                         sub_lo, sub_hi, max_subs);
        for (int s = 0; s < n_sub; s++) {
            if (n_all_subs == cap_all_subs) {
                cap_all_subs = cap_all_subs ? cap_all_subs * 2 : 16;
                all_subs = realloc(all_subs, cap_all_subs * sizeof(SubJob));
            }
            all_subs[n_all_subs++] = (SubJob){k, sub_lo[s], sub_hi[s]};
        }
    }

    Prefetcher *pf = prefetcher_start();

    for (int iter = 0; iter < cfg->niters; iter++) {
        ctx->cur_iter = iter;
        ctx->is_last_iter = (iter == cfg->niters - 1);

        if (n_all_subs > 0) {
            prefetcher_request(pf, shards, nshards,
                               all_subs[0].interval,
                               all_subs[0].slo, all_subs[0].shi);
        }
        for (int i = 0; i < n_all_subs; i++) {
            ChiVertex *vs = prefetcher_wait(pf);
            int32_t slo = all_subs[i].slo, shi = all_subs[i].shi;
            if (i + 1 < n_all_subs) {
                prefetcher_request(pf, shards, nshards,
                                   all_subs[i+1].interval,
                                   all_subs[i+1].slo, all_subs[i+1].shi);
            }
            WorkerArg wa = {.vs = vs, .vid_lo = slo, .ctx = ctx};
            pool_run_chunked(pool, slo, shi, chunk, engine_worker, &wa);
            free_window(vs, shi - slo);
        }
    }

    prefetcher_stop(pf);
    free(all_subs);
    free(sub_lo);
    free(sub_hi);
}
