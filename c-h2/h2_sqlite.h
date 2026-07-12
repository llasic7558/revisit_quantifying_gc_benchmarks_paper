#ifndef H2_SQLITE_H
#define H2_SQLITE_H

#include "h2.h"

int h2_sqlite_run(const char *display_name,
                  int32_t warehouses,
                  int32_t transactions,
                  int num_threads,
                  int num_iterations,
                  int64_t seed,
                  const char *output_dir,
                  const char *workload_stats_path,
                  const char *state_stats_path);

#endif
