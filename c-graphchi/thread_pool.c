#include "thread_pool.h"
#include <stdlib.h>
#include <string.h>

struct ThreadPool {
    int           nthreads;
    pthread_t    *threads;
    pthread_mutex_t  m;
    pthread_cond_t   start_cv;
    pthread_cond_t   done_cv;
    int           shutdown;
    int           epoch;
    int           waiting_done;
    PoolWorker    worker;
    void         *user;
    int64_t       lo;
    int64_t       hi;
    int           chunk;
    _Atomic int64_t cursor;
};

typedef struct { struct ThreadPool *p; int id; } worker_info_t;

static void *worker_main(void *arg) {
    worker_info_t *info = arg;
    ThreadPool *p = info->p;
    int id = info->id;
    int last_epoch = 0;
    for (;;) {
        pthread_mutex_lock(&p->m);
        while (!p->shutdown && p->epoch == last_epoch)
            pthread_cond_wait(&p->start_cv, &p->m);
        if (p->shutdown) { pthread_mutex_unlock(&p->m); break; }
        last_epoch = p->epoch;
        PoolWorker w = p->worker;
        void *u = p->user;
        int64_t hi = p->hi;
        int chunk = p->chunk;
        pthread_mutex_unlock(&p->m);

        for (;;) {
            int64_t my_lo = atomic_fetch_add(&p->cursor, chunk);
            if (my_lo >= hi) break;
            int64_t my_hi = my_lo + chunk;
            if (my_hi > hi) my_hi = hi;
            w(my_lo, my_hi, id, u);
        }

        pthread_mutex_lock(&p->m);
        p->waiting_done++;
        if (p->waiting_done == p->nthreads) pthread_cond_signal(&p->done_cv);
        pthread_mutex_unlock(&p->m);
    }
    free(info);
    return NULL;
}

ThreadPool *pool_create(int nthreads) {
    if (nthreads < 1) nthreads = 1;
    ThreadPool *p = calloc(1, sizeof(*p));
    p->nthreads = nthreads;
    p->threads = calloc(nthreads, sizeof(pthread_t));
    pthread_mutex_init(&p->m, NULL);
    pthread_cond_init(&p->start_cv, NULL);
    pthread_cond_init(&p->done_cv, NULL);
    for (int i = 0; i < nthreads; i++) {
        worker_info_t *info = malloc(sizeof(*info));
        info->p = p; info->id = i;
        pthread_create(&p->threads[i], NULL, worker_main, info);
    }
    return p;
}

void pool_destroy(ThreadPool *p) {
    pthread_mutex_lock(&p->m);
    p->shutdown = 1;
    p->epoch++;
    pthread_cond_broadcast(&p->start_cv);
    pthread_mutex_unlock(&p->m);
    for (int i = 0; i < p->nthreads; i++) pthread_join(p->threads[i], NULL);
    pthread_mutex_destroy(&p->m);
    pthread_cond_destroy(&p->start_cv);
    pthread_cond_destroy(&p->done_cv);
    free(p->threads);
    free(p);
}

void pool_run_chunked(ThreadPool *p, int64_t lo, int64_t hi,
                      int chunk_size, PoolWorker worker, void *user) {
    if (lo >= hi) return;
    pthread_mutex_lock(&p->m);
    p->worker = worker;
    p->user   = user;
    p->lo     = lo;
    p->hi     = hi;
    p->chunk  = chunk_size > 0 ? chunk_size : 64;
    atomic_store(&p->cursor, lo);
    p->waiting_done = 0;
    p->epoch++;
    pthread_cond_broadcast(&p->start_cv);
    while (p->waiting_done != p->nthreads)
        pthread_cond_wait(&p->done_cv, &p->m);
    pthread_mutex_unlock(&p->m);
}

int pool_size(const ThreadPool *p) { return p->nthreads; }
