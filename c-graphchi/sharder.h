#ifndef CGRAPHCHI_SHARDER_H
#define CGRAPHCHI_SHARDER_H

#include "mm_loader.h"
#include "shard.h"

int sharder_build(const char *mm_path, int nshards,
                  Shard **out_shards, int32_t *out_NL, int32_t *out_NR);

#endif
