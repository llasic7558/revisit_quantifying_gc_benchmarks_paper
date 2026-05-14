#include "chi_binary.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

/* Read entire file into a heap buffer. On success, *out_buf is malloc'd and
   *out_len is its size. */
static int read_file(const char *path, uint8_t **out_buf, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0) { fclose(f); return -1; }
    uint8_t *buf = malloc(sz > 0 ? sz : 1);
    if (!buf) { fclose(f); return -1; }
    if (sz > 0 && fread(buf, 1, sz, f) != (size_t)sz) { free(buf); fclose(f); return -1; }
    fclose(f);
    *out_buf = buf;
    *out_len = (size_t)sz;
    return 0;
}

/* Parse intervalsjava: one line per shard, each line is the LAST vertex id
   (inclusive) of that shard. Returns number of intervals parsed. */
static int read_intervals(const char *path, int nshards, int32_t *out_last_vid) {
    uint8_t *buf; size_t len;
    if (read_file(path, &buf, &len) != 0) return -1;
    int n = 0;
    char *p = (char *)buf;
    char *end = p + len;
    while (p < end && n < nshards) {
        char *nl = memchr(p, '\n', (size_t)(end - p));
        size_t ll = nl ? (size_t)(nl - p) : (size_t)(end - p);
        char tmp[32];
        if (ll >= sizeof(tmp)) { free(buf); return -1; }
        memcpy(tmp, p, ll); tmp[ll] = 0;
        out_last_vid[n++] = (int32_t)strtol(tmp, NULL, 10);
        if (!nl) break;
        p = nl + 1;
    }
    free(buf);
    return n;
}

/* Read an integer from a text file. */
static int64_t read_text_int(const char *path) {
    uint8_t *buf; size_t len;
    if (read_file(path, &buf, &len) != 0) return -1;
    char tmp[32];
    size_t cp = len < sizeof(tmp) - 1 ? len : sizeof(tmp) - 1;
    memcpy(tmp, buf, cp); tmp[cp] = 0;
    int64_t v = strtoll(tmp, NULL, 10);
    free(buf);
    return v;
}

/* Decompress all zlib blocks in <blockdir> and concatenate into a flat
   byte buffer. GraphChi names blocks "0", "1", ... Reads block N until a
   block file doesn't exist. */
static int read_edata_blockdir(const char *blockdir_path, uint8_t **out_buf,
                               size_t *out_len) {
    DIR *d = opendir(blockdir_path);
    if (!d) return -1;
    closedir(d);

    size_t cap = 65536, used = 0;
    uint8_t *out = malloc(cap);
    if (!out) return -1;

    for (int block_idx = 0; ; block_idx++) {
        char path[1024];
        snprintf(path, sizeof(path), "%s/%d", blockdir_path, block_idx);
        FILE *f = fopen(path, "rb");
        if (!f) {
            /* Also try compressed path variants just in case. */
            break;
        }
        fseek(f, 0, SEEK_END);
        long csz = ftell(f);
        fseek(f, 0, SEEK_SET);
        uint8_t *cbuf = malloc(csz);
        if (!cbuf) { fclose(f); free(out); return -1; }
        if (fread(cbuf, 1, csz, f) != (size_t)csz) {
            free(cbuf); fclose(f); free(out); return -1;
        }
        fclose(f);

        /* Inflate. GraphChi uses zlib (deflate) on each block; max expanded
           size is the GraphChi block constant 4MB. Start at 4MB, grow if needed. */
        size_t dcap = 4 * 1024 * 1024;
        for (;;) {
            uint8_t *dbuf = malloc(dcap);
            if (!dbuf) { free(cbuf); free(out); return -1; }
            uLongf dlen = (uLongf)dcap;
            int rc = uncompress(dbuf, &dlen, cbuf, (uLong)csz);
            if (rc == Z_OK) {
                if (used + dlen > cap) {
                    while (used + dlen > cap) cap *= 2;
                    uint8_t *nout = realloc(out, cap);
                    if (!nout) { free(dbuf); free(cbuf); free(out); return -1; }
                    out = nout;
                }
                memcpy(out + used, dbuf, dlen);
                used += dlen;
                free(dbuf);
                break;
            } else if (rc == Z_BUF_ERROR) {
                free(dbuf);
                dcap *= 2;
                if (dcap > (size_t)64 * 1024 * 1024) {
                    free(cbuf); free(out); return -1;
                }
                continue;
            } else {
                free(dbuf); free(cbuf); free(out);
                fprintf(stderr, "uncompress failed for %s (rc=%d)\n", path, rc);
                return -1;
            }
        }
        free(cbuf);
    }

    *out_buf = out;
    *out_len = used;
    return 0;
}

/* Parse a single shard's .adj file to produce (src, dst) pairs. weights[] has
   num_weights entries; the (src, dst) pairs we emit correspond to those weights
   in order (GraphChi writes adj pairs in the same order as it writes edge data). */
typedef struct {
    int32_t src, dst;
} AdjPair;

static int parse_adj(const uint8_t *adj, size_t adj_len,
                     int32_t *out_src, int32_t *out_dst, int64_t expected_edges) {
    size_t off = 0;
    int32_t vid = 0;
    int64_t i = 0;

    while (off < adj_len) {
        if (off >= adj_len) break;
        uint32_t count = adj[off++];

        if (count == 0) {
            if (off >= adj_len) break;
            uint32_t skip = adj[off++];
            vid += 1 + (int32_t)skip;
            continue;
        }

        if (count == 255) {
            if (off + 4 > adj_len) return -1;
            count = (uint32_t)adj[off] | ((uint32_t)adj[off+1] << 8) |
                    ((uint32_t)adj[off+2] << 16) | ((uint32_t)adj[off+3] << 24);
            off += 4;
        }

        for (uint32_t k = 0; k < count; k++) {
            if (off + 4 > adj_len) return -1;
            int32_t dst = (int32_t)((uint32_t)adj[off] | ((uint32_t)adj[off+1] << 8) |
                                    ((uint32_t)adj[off+2] << 16) | ((uint32_t)adj[off+3] << 24));
            off += 4;
            if (i >= expected_edges) return -1;
            out_src[i] = vid;
            out_dst[i] = dst;
            i++;
        }
        vid++;
    }

    if (i != expected_edges) {
        fprintf(stderr, "parse_adj: produced %lld pairs, expected %lld\n",
                (long long)i, (long long)expected_edges);
        return -1;
    }
    return 0;
}

int chi_binary_load(const char *base, int nshards,
                    Shard **out_shards, int32_t *out_NL, int32_t *out_NR,
                    int32_t *out_num_vertices, int64_t *out_nnz) {
    /* .matrixinfo */
    char path[1024];
    snprintf(path, sizeof(path), "%s.matrixinfo", base);
    uint8_t *mi_buf; size_t mi_len;
    if (read_file(path, &mi_buf, &mi_len) != 0) {
        fprintf(stderr, "chi_binary_load: cannot read %s\n", path);
        return -1;
    }
    long long nr, nc, nz;
    if (sscanf((char *)mi_buf, "%lld %lld %lld", &nr, &nc, &nz) != 3) {
        fprintf(stderr, "chi_binary_load: bad matrixinfo\n"); free(mi_buf); return -1;
    }
    free(mi_buf);
    *out_NL = (int32_t)nr; *out_NR = (int32_t)nc;

    /* .intervalsjava */
    snprintf(path, sizeof(path), "%s.%d.intervalsjava", base, nshards);
    int32_t *last_vid = calloc(nshards, sizeof(int32_t));
    int n = read_intervals(path, nshards, last_vid);
    if (n != nshards) {
        fprintf(stderr, "chi_binary_load: intervalsjava has %d entries, expected %d\n",
                n, nshards);
        free(last_vid); return -1;
    }

    Shard *shards = calloc(nshards, sizeof(Shard));

    for (int k = 0; k < nshards; k++) {
        int32_t vid_lo = (k == 0) ? 0 : last_vid[k-1] + 1;
        int32_t vid_hi = last_vid[k] + 1;  /* exclusive */
        shard_init(&shards[k], vid_lo, vid_hi);

        /* e4B size -> total byte count of edge weight data */
        snprintf(path, sizeof(path), "%s.edata_java.e4B.%d_%d.size", base, k, nshards);
        int64_t edata_bytes = read_text_int(path);
        if (edata_bytes < 0) {
            fprintf(stderr, "chi_binary_load: cannot read %s\n", path);
            goto fail;
        }
        int64_t num_edges = edata_bytes / 4;

        /* Decompress e4B blockdir */
        snprintf(path, sizeof(path), "%s.edata_java.e4B.%d_%d.Z._blockdir_4194304",
                 base, k, nshards);
        uint8_t *edata_bytes_raw = NULL; size_t edata_len = 0;
        if (read_edata_blockdir(path, &edata_bytes_raw, &edata_len) != 0) {
            fprintf(stderr, "chi_binary_load: cannot read edata blockdir %s\n", path);
            goto fail;
        }
        if ((int64_t)edata_len != edata_bytes) {
            fprintf(stderr, "chi_binary_load: edata mismatch for shard %d: got %zu, expected %lld\n",
                    k, edata_len, (long long)edata_bytes);
            free(edata_bytes_raw);
            goto fail;
        }

        /* .adj */
        snprintf(path, sizeof(path), "%s.edata_java.%d_%d.adj", base, k, nshards);
        uint8_t *adj_buf; size_t adj_len;
        if (read_file(path, &adj_buf, &adj_len) != 0) {
            free(edata_bytes_raw);
            fprintf(stderr, "chi_binary_load: cannot read %s\n", path); goto fail;
        }

        shard_alloc_arrays(&shards[k], num_edges);
        int32_t *tmp_src = malloc(num_edges * sizeof(int32_t));
        int32_t *tmp_dst = malloc(num_edges * sizeof(int32_t));
        if (parse_adj(adj_buf, adj_len, tmp_src, tmp_dst, num_edges) != 0) {
            free(tmp_src); free(tmp_dst); free(adj_buf); free(edata_bytes_raw);
            fprintf(stderr, "chi_binary_load: parse_adj failed for shard %d\n", k);
            goto fail;
        }
        free(adj_buf);

        /* Copy into shard arrays, pair with weights. Weights are stored as
           little-endian 4-byte floats in edata_bytes_raw. */
        for (int64_t i = 0; i < num_edges; i++) {
            shards[k].src[i] = tmp_src[i];
            shards[k].dst[i] = tmp_dst[i];
            float w;
            memcpy(&w, edata_bytes_raw + i * 4, 4);
            shards[k].weight[i] = w;
        }
        free(tmp_src); free(tmp_dst); free(edata_bytes_raw);
        shard_build_src_offsets(&shards[k]);
    }

    *out_num_vertices = last_vid[nshards-1] + 1;
    int64_t total_edges = 0;
    for (int k = 0; k < nshards; k++) total_edges += shards[k].num_edges;
    *out_nnz = total_edges;

    free(last_vid);
    *out_shards = shards;
    return 0;

fail:
    for (int k = 0; k < nshards; k++) shard_free(&shards[k]);
    free(shards);
    free(last_vid);
    return -1;
}
