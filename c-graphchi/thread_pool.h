#ifndef CGRAPHCHI_THREAD_POOL_H
#define CGRAPHCHI_THREAD_POOL_H

#include <stdint.h>
#include <pthread.h>
#include <stdatomic.h>

typedef struct ThreadPool ThreadPool;

typedef void (*PoolWorker)(int64_t lo, int64_t hi, int thread_id, void *user);

ThreadPool *pool_create(int nthreads);
void        pool_destroy(ThreadPool *p);

void        pool_run_chunked(ThreadPool *p, int64_t lo, int64_t hi,
                             int chunk_size, PoolWorker worker, void *user);

int         pool_size(const ThreadPool *p);

#endif
