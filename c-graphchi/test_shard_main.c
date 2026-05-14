#include "shard.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    Shard s;
    shard_init(&s, 0, 100);
    shard_alloc_arrays(&s, 8);
    int32_t src[8] = {2,2,3,5,5,5,7,9};
    int32_t dst[8] = {0,1,2,3,4,5,6,7};
    float    w [8] = {1,2,3,4,5,6,7,8};
    for (int i = 0; i < 8; i++) { s.src[i]=src[i]; s.dst[i]=dst[i]; s.weight[i]=w[i]; }
    shard_build_src_offsets(&s);

    int64_t f, l;

    shard_src_range(&s, 2, 3, &f, &l);
    if (f != 0 || l != 2) { fprintf(stderr, "range[2,3) = [%lld,%lld), expected [0,2)\n", (long long)f, (long long)l); return 1; }

    shard_src_range(&s, 5, 6, &f, &l);
    if (f != 3 || l != 6) { fprintf(stderr, "range[5,6) = [%lld,%lld), expected [3,6)\n", (long long)f, (long long)l); return 1; }

    shard_src_range(&s, 4, 6, &f, &l);
    if (f != 3 || l != 6) { fprintf(stderr, "range[4,6) = [%lld,%lld), expected [3,6)\n", (long long)f, (long long)l); return 1; }

    shard_src_range(&s, 0, 2, &f, &l);
    if (f != 0 || l != 0) { fprintf(stderr, "range[0,2) should be empty\n"); return 1; }

    shard_src_range(&s, 10, 20, &f, &l);
    if (f != 0 || l != 0) { fprintf(stderr, "range[10,20) should be empty\n"); return 1; }

    shard_src_range(&s, 0, 100, &f, &l);
    if (f != 0 || l != 8) { fprintf(stderr, "range[0,100) should cover all 8\n"); return 1; }

    shard_free(&s);
    printf("shard: range queries correct on 8-edge fixture\n");
    return 0;
}
