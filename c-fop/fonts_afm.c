/* fonts_afm.c — minimal AFM parser and font registry. */

#include "fonts_afm.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <errno.h>
#include <dirent.h>
#include <strings.h>

/* ---- Minimal Adobe glyph name → Unicode table.
 * Covers ASCII printable, common Latin-1, a few punctuation/symbols.
 * Extended in Phase 2 with the full Adobe Glyph List. */
typedef struct { const char *name; uint32_t cp; } glyph_name_t;

static const glyph_name_t GLYPH_NAMES[] = {
    {"space", 32}, {"exclam", 33}, {"quotedbl", 34}, {"numbersign", 35},
    {"dollar", 36}, {"percent", 37}, {"ampersand", 38}, {"quoteright", 8217},
    {"parenleft", 40}, {"parenright", 41}, {"asterisk", 42}, {"plus", 43},
    {"comma", 44}, {"hyphen", 45}, {"period", 46}, {"slash", 47},
    {"zero", 48}, {"one", 49}, {"two", 50}, {"three", 51}, {"four", 52},
    {"five", 53}, {"six", 54}, {"seven", 55}, {"eight", 56}, {"nine", 57},
    {"colon", 58}, {"semicolon", 59}, {"less", 60}, {"equal", 61},
    {"greater", 62}, {"question", 63}, {"at", 64},
    {"A", 65}, {"B", 66}, {"C", 67}, {"D", 68}, {"E", 69}, {"F", 70},
    {"G", 71}, {"H", 72}, {"I", 73}, {"J", 74}, {"K", 75}, {"L", 76},
    {"M", 77}, {"N", 78}, {"O", 79}, {"P", 80}, {"Q", 81}, {"R", 82},
    {"S", 83}, {"T", 84}, {"U", 85}, {"V", 86}, {"W", 87}, {"X", 88},
    {"Y", 89}, {"Z", 90},
    {"bracketleft", 91}, {"backslash", 92}, {"bracketright", 93},
    {"asciicircum", 94}, {"underscore", 95}, {"quoteleft", 8216},
    {"a", 97}, {"b", 98}, {"c", 99}, {"d", 100}, {"e", 101}, {"f", 102},
    {"g", 103}, {"h", 104}, {"i", 105}, {"j", 106}, {"k", 107}, {"l", 108},
    {"m", 109}, {"n", 110}, {"o", 111}, {"p", 112}, {"q", 113}, {"r", 114},
    {"s", 115}, {"t", 116}, {"u", 117}, {"v", 118}, {"w", 119}, {"x", 120},
    {"y", 121}, {"z", 122},
    {"braceleft", 123}, {"bar", 124}, {"braceright", 125}, {"asciitilde", 126},
    {"endash", 8211}, {"emdash", 8212},
};

static uint32_t glyph_name_to_cp(const char *name) {
    for (size_t i = 0; i < sizeof(GLYPH_NAMES) / sizeof(GLYPH_NAMES[0]); i++) {
        if (strcmp(GLYPH_NAMES[i].name, name) == 0) return GLYPH_NAMES[i].cp;
    }
    return 0;
}

static void font_add_glyph(font_t *f, uint32_t cp, int32_t width) {
    if (cp == 0) return;
    if (f->n_glyphs == f->cap_glyphs) {
        size_t nc = f->cap_glyphs ? f->cap_glyphs * 2 : 32;
        font_glyph_t *ng = TRACKED_REALLOC(f->glyphs, nc * sizeof(*ng));
        if (!ng) return;
        f->glyphs = ng;
        f->cap_glyphs = nc;
    }
    f->glyphs[f->n_glyphs].codepoint = (int32_t)cp;
    f->glyphs[f->n_glyphs].width = width;
    f->n_glyphs++;
}

void font_free(font_t *f) {
    if (!f) return;
    TRACKED_FREE(f->family);
    TRACKED_FREE(f->full_name);
    TRACKED_FREE(f->glyphs);
    TRACKED_FREE(f);
}

int32_t font_char_width(const font_t *f, uint32_t codepoint) {
    if (!f) return 500;
    for (size_t i = 0; i < f->n_glyphs; i++) {
        if ((uint32_t)f->glyphs[i].codepoint == codepoint) return f->glyphs[i].width;
    }
    return 500;  /* sensible default for unknown glyphs */
}

/* ---- AFM line parser ---- */

static int parse_charmetric(const char *line, int32_t *out_width, char *out_name, size_t name_cap) {
    /* Lines look like: "C 65 ; WX 667 ; N A ; B 14 0 654 718 ;" */
    *out_width = 0;
    out_name[0] = '\0';

    const char *p = line;
    while (*p) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        if (p[0] == 'W' && p[1] == 'X') {
            p += 2;
            while (*p == ' ') p++;
            *out_width = atoi(p);
        } else if (p[0] == 'N' && p[1] == ' ') {
            p += 2;
            size_t i = 0;
            while (*p && *p != ' ' && *p != ';' && i + 1 < name_cap) out_name[i++] = *p++;
            out_name[i] = '\0';
        }
        while (*p && *p != ';') p++;
        if (*p == ';') p++;
    }
    return out_name[0] ? 0 : -1;
}

fop_status_t afm_parse_file(const char *path, font_t **out, error_context_t *ec) {
    *out = NULL;
    FILE *f = fopen(path, "r");
    if (!f) {
        fop_set_error(ec, FOP_ERR_IO, "fonts_afm", 0, 0, "fopen %s: %s", path, strerror(errno));
        return FOP_ERR_IO;
    }
    font_t *fnt = TRACKED_CALLOC(1, sizeof(*fnt));
    if (!fnt) { fclose(f); return FOP_ERR_OOM; }
    fnt->units_per_em = 1000;
    fnt->bbox[0] = fnt->bbox[1] = fnt->bbox[2] = fnt->bbox[3] = 0;

    char line[512];
    int in_metrics = 0;
    while (fgets(line, sizeof(line), f)) {
        /* Strip trailing newline */
        size_t L = strlen(line);
        while (L > 0 && (line[L-1] == '\n' || line[L-1] == '\r')) line[--L] = '\0';

        if (!in_metrics) {
            if (strncmp(line, "FontName ", 9) == 0) {
                fnt->full_name = TRACKED_STRDUP(line + 9);
                fnt->bold   = strstr(line + 9, "Bold")   ? true : false;
                fnt->italic = (strstr(line + 9, "Italic") || strstr(line + 9, "Oblique")) ? true : false;
            } else if (strncmp(line, "FamilyName ", 11) == 0) {
                fnt->family = TRACKED_STRDUP(line + 11);
            } else if (strncmp(line, "Ascender ", 9) == 0) {
                fnt->ascender = atoi(line + 9);
            } else if (strncmp(line, "Descender ", 10) == 0) {
                fnt->descender = atoi(line + 10);
            } else if (strncmp(line, "CapHeight ", 10) == 0) {
                fnt->cap_height = atoi(line + 10);
            } else if (strncmp(line, "XHeight ", 8) == 0) {
                fnt->x_height = atoi(line + 8);
            } else if (strncmp(line, "FontBBox ", 9) == 0) {
                sscanf(line + 9, "%d %d %d %d",
                       &fnt->bbox[0], &fnt->bbox[1], &fnt->bbox[2], &fnt->bbox[3]);
            } else if (strncmp(line, "StartCharMetrics", 16) == 0) {
                in_metrics = 1;
            }
        } else {
            if (strncmp(line, "EndCharMetrics", 14) == 0) { in_metrics = 0; continue; }
            if (line[0] != 'C') continue;
            int32_t w;
            char name[64];
            if (parse_charmetric(line, &w, name, sizeof(name)) == 0) {
                font_add_glyph(fnt, glyph_name_to_cp(name), w);
            }
        }
    }
    fclose(f);

    if (!fnt->family && fnt->full_name) {
        /* Some AFMs omit FamilyName; derive from FullName by stripping style suffix. */
        char *cp = TRACKED_STRDUP(fnt->full_name);
        if (cp) {
            char *dash = strchr(cp, '-');
            if (dash) *dash = '\0';
            fnt->family = cp;
        }
    }
    if (!fnt->family) fnt->family = TRACKED_STRDUP("Unknown");

    *out = fnt;
    return FOP_OK;
}

/* ---- Registry ---- */

font_registry_t *font_registry_new(void) {
    return TRACKED_CALLOC(1, sizeof(font_registry_t));
}

void font_registry_free(font_registry_t *r) {
    if (!r) return;
    for (size_t i = 0; i < r->n_fonts; i++) font_free(r->fonts[i]);
    TRACKED_FREE(r->fonts);
    TRACKED_FREE(r);
}

static void registry_add(font_registry_t *r, font_t *f) {
    if (r->n_fonts == r->cap_fonts) {
        size_t nc = r->cap_fonts ? r->cap_fonts * 2 : 8;
        font_t **nf = TRACKED_REALLOC(r->fonts, nc * sizeof(*nf));
        if (!nf) { font_free(f); return; }
        r->fonts = nf;
        r->cap_fonts = nc;
    }
    r->fonts[r->n_fonts++] = f;
}

fop_status_t font_registry_load_dir(font_registry_t *r, const char *dir, error_context_t *ec) {
    DIR *d = opendir(dir);
    if (!d) {
        fop_set_error(ec, FOP_ERR_IO, "fonts_afm", 0, 0, "opendir %s: %s", dir, strerror(errno));
        return FOP_ERR_IO;
    }
    struct dirent *de;
    int loaded = 0;
    while ((de = readdir(d)) != NULL) {
        size_t L = strlen(de->d_name);
        if (L < 4 || strcmp(de->d_name + L - 4, ".afm") != 0) continue;
        char path[1024];
        snprintf(path, sizeof(path), "%s/%s", dir, de->d_name);
        font_t *f = NULL;
        if (afm_parse_file(path, &f, ec) == FOP_OK && f) {
            registry_add(r, f);
            loaded++;
        }
    }
    closedir(d);
    if (loaded == 0) {
        fop_set_error(ec, FOP_ERR_IO, "fonts_afm", 0, 0, "no .afm files in %s", dir);
        return FOP_ERR_IO;
    }
    return FOP_OK;
}

font_t *font_lookup(const font_registry_t *r, const char *family, bool bold, bool italic) {
    if (!r || r->n_fonts == 0) return NULL;
    /* Exact match first. */
    for (size_t i = 0; i < r->n_fonts; i++) {
        font_t *f = r->fonts[i];
        if (family && f->family && strcasecmp(f->family, family) == 0
            && f->bold == bold && f->italic == italic) return f;
    }
    /* Family match, ignoring style. */
    for (size_t i = 0; i < r->n_fonts; i++) {
        font_t *f = r->fonts[i];
        if (family && f->family && strcasecmp(f->family, family) == 0) return f;
    }
    /* Helvetica fallback. */
    for (size_t i = 0; i < r->n_fonts; i++) {
        font_t *f = r->fonts[i];
        if (f->family && strcasecmp(f->family, "Helvetica") == 0
            && f->bold == bold && f->italic == italic) return f;
    }
    /* Anything. */
    return r->fonts[0];
}
