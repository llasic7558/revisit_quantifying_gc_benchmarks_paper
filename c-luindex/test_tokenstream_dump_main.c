/* C-side token-stream dumper for diff tests against LuceneTokenStreamDumper.
 *
 * For each line of input (title\tdate\tbody), emit one TSV row per token:
 *   tso:   doc_id \t type \t start \t end
 *   tsmf:  doc_id \t term \t start \t end \t type
 *   all:   doc_id \t term \t start \t end \t type \t posinc
 *
 * tso uses the raw scanner (no attributes). tsmf and all use the
 * StandardTokenizer wrapper so term text, offsets, type, and posinc come
 * from the shared attribute objects.
 */

#include "std_tokenizer_impl.h"
#include "std_tokenizer.h"
#include "lowercase_filter.h"
#include "std_analyzer.h"
#include "token_stream.h"
#include "char_term_attr.h"
#include "offset_attr.h"
#include "type_attr.h"
#include "posinc_attr.h"
#include "lucene_chars.h"
#include "luindex.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *type_name(int t) {
    switch (t) {
        case STI_ALPHANUM:        return "<ALPHANUM>";
        case STI_NUM:             return "<NUM>";
        case STI_SOUTHEAST_ASIAN: return "<SOUTHEAST_ASIAN>";
        case STI_IDEOGRAPHIC:     return "<IDEOGRAPHIC>";
        case STI_HIRAGANA:        return "<HIRAGANA>";
        case STI_KATAKANA:        return "<KATAKANA>";
        case STI_HANGUL:          return "<HANGUL>";
        case STI_EMOJI:           return "<EMOJI>";
        default:                  return "<?>";
    }
}

static char *getline_chomp(FILE *f) {
    static char *buf = NULL;
    static size_t cap = 0;
    if (!buf) { cap = 1 << 16; buf = malloc(cap); }
    size_t n = 0;
    int c;
    while ((c = fgetc(f)) != EOF) {
        if (n + 1 >= cap) { cap *= 2; buf = realloc(buf, cap); }
        if (c == '\n') break;
        buf[n++] = (char)c;
    }
    if (c == EOF && n == 0) return NULL;
    while (n && buf[n - 1] == '\r') n--;
    buf[n] = 0;
    return buf;
}

static void dump_tso(FILE *in, FILE *out) {
    StdTokenizerImpl *s = sti_new();
    int doc_id = 0;
    char *line;
    while ((line = getline_chomp(in)) != NULL) {
        const char *p1 = strchr(line, '\t');
        const char *p2 = p1 ? strchr(p1 + 1, '\t') : NULL;
        const char *body = p2 ? p2 + 1 : "";
        int32_t body_len = (int32_t)strlen(body);
        char16_t *u16 = malloc((size_t)(body_len + 1) * sizeof(char16_t));
        int32_t u16_len = lc_utf8_to_utf16(body, body_len, u16, body_len + 1);
        sti_set_reader(s, u16, u16_len);
        int tok;
        while ((tok = sti_get_next_token(s)) != STI_YYEOF) {
            int32_t start = sti_yychar(s);
            int32_t len = sti_yylength(s);
            fprintf(out, "%d\t%s\t%d\t%d\n", doc_id, type_name(tok), start, start + len);
        }
        free(u16);
        doc_id++;
    }
    sti_free(s);
}

static void dump_via_analyzer(FILE *in, FILE *out, int emit_posinc) {
    StandardAnalyzer *an = std_analyzer_new();
    int doc_id = 0;
    char *line;
    char utf8_buf[2048];
    while ((line = getline_chomp(in)) != NULL) {
        const char *p1 = strchr(line, '\t');
        const char *p2 = p1 ? strchr(p1 + 1, '\t') : NULL;
        const char *body = p2 ? p2 + 1 : "";
        int32_t body_len = (int32_t)strlen(body);
        TokenStream *ts = std_analyzer_token_stream(an, body, body_len);
        ts->reset(ts);
        while (ts->increment_token(ts)) {
            int32_t n = cta_to_utf8(ts->term_attr, utf8_buf, sizeof utf8_buf - 1);
            utf8_buf[n] = 0;
            int32_t s = oa_start(ts->offset_attr);
            int32_t e = oa_end(ts->offset_attr);
            const char *ty = ta_type(ts->type_attr);
            if (emit_posinc) {
                int32_t pi = pia_get(ts->posinc_attr);
                fprintf(out, "%d\t%s\t%d\t%d\t%s\t%d\n", doc_id, utf8_buf, s, e, ty, pi);
            } else {
                fprintf(out, "%d\t%s\t%d\t%d\t%s\n", doc_id, utf8_buf, s, e, ty);
            }
        }
        ts->end(ts);
        ts->close(ts);
        doc_id++;
    }
    std_analyzer_free(an);
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <input> <out.tsv> [--fields=tso|tsmf|all]\n", argv[0]);
        return 1;
    }
    const char *fields = "tso";
    for (int i = 3; i < argc; i++) {
        if (strncmp(argv[i], "--fields=", 9) == 0) fields = argv[i] + 9;
    }
    FILE *in = fopen(argv[1], "r");
    FILE *out = fopen(argv[2], "w");
    if (!in || !out) { perror("open"); return 2; }

    if (strcmp(fields, "tso") == 0)       dump_tso(in, out);
    else if (strcmp(fields, "tsmf") == 0) dump_via_analyzer(in, out, 0);
    else if (strcmp(fields, "all") == 0)  dump_via_analyzer(in, out, 1);
    else { fprintf(stderr, "bad --fields=%s\n", fields); return 3; }

    fclose(in);
    fclose(out);
    return 0;
}
