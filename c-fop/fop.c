/* fop.c — c-fop top-level driver (Phase 1 skeleton). */

#include "fop.h"
/* Direct includes for the pipeline stages. Some symbols (e.g. area_t,
 * fo_node_t) are available transitively via pdf_writer.h, but we include
 * each stage's header directly here because fop.c uses their public API
 * directly. IWYU pragmas suppress clangd's "unused-include" false positives. */
#include "fo_tree.h"     // IWYU pragma: keep
#include "fonts_afm.h"   // IWYU pragma: keep
#include "layout_page.h" // IWYU pragma: keep
#include "pdf_writer.h"  // IWYU pragma: keep
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

/* Forward declarations of pipeline entry points (filled in by later tasks). */
fop_status_t fop_process_file(const char *in_path, const char *out_dir,
                              const char *fonts_dir, error_context_t *ec);

static void print_help(void) {
    fputs(
        "Usage: fop [options]\n"
        "\n"
        "Phase 1 options:\n"
        "      --input FILE         Process a single .fo file (required in Phase 1)\n"
        "  -o, --output-dir DIR     Output directory for PDFs (default: ./scratch)\n"
        "  -F, --fonts-dir DIR      AFM font directory (default: ./fonts)\n"
        "      --alloc-stats        Print allocation counters at end of run\n"
        "      --help               Print this help and exit\n",
        stderr);
}

typedef struct {
    const char *input;
    const char *output_dir;
    const char *fonts_dir;
    int         alloc_stats;
} cfop_config_t;

static int parse_args(int argc, char **argv, cfop_config_t *cfg) {
    cfg->input = NULL;
    cfg->output_dir = "scratch";
    cfg->fonts_dir = "fonts";
    cfg->alloc_stats = 0;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--help")) { print_help(); exit(0); }
        else if (!strcmp(a, "--input") && i + 1 < argc) { cfg->input = argv[++i]; }
        else if ((!strcmp(a, "-o") || !strcmp(a, "--output-dir")) && i + 1 < argc) { cfg->output_dir = argv[++i]; }
        else if ((!strcmp(a, "-F") || !strcmp(a, "--fonts-dir")) && i + 1 < argc) { cfg->fonts_dir = argv[++i]; }
        else if (!strcmp(a, "--alloc-stats")) { cfg->alloc_stats = 1; }
        else { fprintf(stderr, "fop: unknown argument: %s\n", a); print_help(); return -1; }
    }
    if (!cfg->input) { fprintf(stderr, "fop: --input is required (Phase 1)\n"); print_help(); return -1; }
    return 0;
}

static const char *stage_name(int s) {
    switch (s) {
        case FOP_STAGE_XML:     return "xml_parse";
        case FOP_STAGE_FO_TREE: return "fo_tree";
        case FOP_STAGE_PROPS:   return "fo_properties";
        case FOP_STAGE_LAYOUT:  return "layout";
        case FOP_STAGE_RENDER:  return "pdf_render";
        case FOP_STAGE_PDF:     return "pdf_write";
        default:                return "unknown";
    }
}

static void print_alloc_stats(void) {
    fprintf(stderr, "\n[fop] allocation stats\n");
    fprintf(stderr, "  total: %ld allocs, %ld bytes, %ld freed\n",
            alloc_count, alloc_bytes, free_count);
    long leaked = alloc_count - free_count;
    if (leaked) fprintf(stderr, "  LEAK: %ld allocations not freed\n", leaked);
    fprintf(stderr, "  per-stage:\n");
    for (int s = 0; s < FOP_STAGE__COUNT; s++) {
        fprintf(stderr, "    %-14s %8ld allocs  %10ld bytes\n",
                stage_name(s), stage_alloc_count[s], stage_alloc_bytes[s]);
    }
    fprintf(stderr, "  size buckets:\n");
    static const char *buckets[8] = {"<=16","17-32","33-64","65-128","129-256","257-1024","1025-4096",">4096"};
    for (int i = 0; i < 8; i++) {
        fprintf(stderr, "    %-10s %ld\n", buckets[i], alloc_by_bucket[i]);
    }
}

int main(int argc, char **argv) {
    cfop_config_t cfg;
    if (parse_args(argc, argv, &cfg) != 0) return 1;

    track_allocs = cfg.alloc_stats ? 1 : 0;

    error_context_t ec;
    fop_error_init(&ec);

    fprintf(stderr, "[fop] processing %s\n", cfg.input);

    clock_t t0 = clock();
    fop_status_t st = fop_process_file(cfg.input, cfg.output_dir, cfg.fonts_dir, &ec);
    clock_t t1 = clock();

    if (st != FOP_OK) {
        fprintf(stderr, "[fop] FAILED (%d) at stage=%s line=%d col=%d: %s\n",
                (int)st, ec.stage ? ec.stage : "?", ec.line, ec.col, ec.message);
        return 2;
    }

    fprintf(stderr, "[fop] done in %.3fs\n", (double)(t1 - t0) / CLOCKS_PER_SEC);

    if (cfg.alloc_stats) print_alloc_stats();
    return 0;
}

/* Compute output path: out_dir/<basename>.pdf */
static void compute_out_path(const char *in_path, const char *out_dir, char *out, size_t out_cap) {
    const char *base = strrchr(in_path, '/');
    base = base ? base + 1 : in_path;
    char stem[256];
    strncpy(stem, base, sizeof(stem) - 1);
    stem[sizeof(stem) - 1] = '\0';
    char *dot = strrchr(stem, '.');
    if (dot) *dot = '\0';
    snprintf(out, out_cap, "%s/%s.pdf", out_dir, stem);
}

/* Global font registry — loaded once on first call and retained across files.
 * Mirrors FOP's font cache. Intentionally never freed: the AFM strings,
 * glyph arrays, and font_t records show up as ~85 unfreed allocations under
 * --alloc-stats, all attributable to this registry. See design doc §7.1. */
static font_registry_t *g_fonts = NULL;

fop_status_t fop_process_file(const char *in_path, const char *out_dir,
                              const char *fonts_dir, error_context_t *ec) {
    fop_status_t st;
    fo_node_t *root = NULL;
    area_t    *area = NULL;
    pdf_doc_t *doc  = NULL;

    if (!g_fonts) {
        /* Load into a local, publish to g_fonts only after success.
         * Otherwise a failed first call would leave a half-init registry
         * that subsequent calls would silently reuse. */
        font_registry_t *fr = font_registry_new();
        if (!fr) { st = FOP_ERR_OOM; goto fail; }
        st = font_registry_load_dir(fr, fonts_dir ? fonts_dir : "fonts", ec);
        if (st != FOP_OK) { font_registry_free(fr); goto fail; }
        g_fonts = fr;
    }

    st = fo_tree_build_from_file(in_path, &root, ec);
    if (st != FOP_OK) goto fail;

    area = layout_page_sequence(root, g_fonts);
    if (!area) {
        fop_set_error(ec, FOP_ERR_LAYOUT, "layout", 0, 0, "layout produced no area tree");
        st = FOP_ERR_LAYOUT;
        goto fail;
    }

    doc = pdf_doc_new();
    if (!doc) { st = FOP_ERR_OOM; goto fail; }
    st = pdf_doc_add_page(doc, area, ec);
    if (st != FOP_OK) goto fail;

    char out_path[1024];
    compute_out_path(in_path, out_dir, out_path, sizeof(out_path));
    st = pdf_doc_write_file(doc, out_path, false, ec);
    if (st != FOP_OK) goto fail;

    fprintf(stderr, "[fop] wrote %s\n", out_path);

    pdf_doc_free(doc);
    area_free_recursive(area);
    fo_node_free_recursive(root);
    return FOP_OK;

fail:
    pdf_doc_free(doc);
    area_free_recursive(area);
    fo_node_free_recursive(root);
    return st;
}
