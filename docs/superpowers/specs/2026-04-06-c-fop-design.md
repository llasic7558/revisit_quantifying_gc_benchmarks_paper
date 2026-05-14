# c-fop: Java-to-C Port of the DaCapo FOP Benchmark — Design

**Status:** Design — awaiting implementation plan
**Author:** Brainstorming session, 2026-04-06
**Target directory:** `benchmarks/c-fop/`

## 1. Purpose and context

Port the DaCapo `fop` benchmark (Apache FOP — XSL-FO to PDF formatter) from Java to C. c-fop joins the existing explicit-memory-management baselines used by the Hertz & Berger (OOPSLA 2005) replication study: c-luindex, c-lusearch, c-sunflow, c-xalan, c-h2, c-pmd, c-zxing.

In the study's framing:

```
Java + G1GC              → Real-world GC cost
Java + Oracle GC         → Simulated explicit MM (paper's methodology)
C + malloc/free          → True explicit MM baseline (this port)
C + mimalloc/jemalloc    → Optimized allocator variants
```

The design goal is **structural 1:1 fidelity to Apache FOP's real pipeline**, at an **algorithmically faithful** level, covering **all 54 `.fo` files** in `dacapo-23.11-MR2-chopin/dat/fop/`. "Mirror the work" is the primary directive: the C port runs the same pipeline stages as Java FOP, on the same inputs, implementing the same algorithms, so that the allocation pattern emerges naturally from the work rather than being synthesized to hit a target profile.

## 2. What FOP does and how DaCapo invokes it

Apache FOP (Formatting Objects Processor) is an XSL-FO → PDF renderer. Its pipeline:

1. **Parse** — Xerces SAX parser reads the `.fo` XML file.
2. **FO tree** — `FOTreeBuilder` (a SAX handler) constructs an in-memory tree of `FONode` subclasses.
3. **Property binding** — each node's `PropertyList` resolves inheritance, shorthands, percentages, and initial values.
4. **Layout** — layout managers (Block, Inline, Table, List, Page) walk the FO tree and produce an area tree, applying Knuth-Plass line breaking, table column resolution, list formatting, and page breaking.
5. **Render** — `PDFRenderer` walks the area tree, producing a `PDFDocument` object graph.
6. **Serialize** — PDF is written to disk with xref, trailer, and indirect object streams.

**DaCapo harness configuration** (`META-INF/cnf/fop.cnf` inside `dacapo-23.11-MR2-chopin.jar`):

- Harness class: `org.dacapo.harness.Fop`
- `small`: single file `${DATA}/fop/alignment.fo`, 1 iteration
- `default`: every `.fo` file in `${DATA}/fop/` (54 files, 1.2 MB total)
- No `large` size
- Validation: MD5 of stdout and stderr. `small` stdout validation is disabled (debug output makes it non-deterministic).

**Input corpus** (`dacapo-23.11-MR2-chopin/dat/fop/`, 54 files, 1.2 MB):

- Range: helloworld.fo (1.3 KB, 1 block) → embedding.fo (108 KB)
- Total FO element count across all files: 3,460 blocks, 505 inlines, 2,599 tables, 1,463 cells, 1,017 list items.
- `alignment.fo` (the `small` input) uses `fo:instream-foreign-object` with inline SVG (rects, lines, paths).

## 3. Scope decisions

| Concern | Decision |
|---|---|
| **Faithfulness** | Structural 1:1, algorithmically faithful (Knuth-Plass line breaking, real table column resolution, real page breaking). |
| **Coverage** | All 54 `.fo` files run to completion. |
| **Fonts** | AFM files loaded at runtime from `c-fop/fonts/`. Base14 fonts only. PDF references fonts by name without embedding. |
| **External images** | Full decoding via system `zlib` (PNG) and `libjpeg` (JPEG). Header-parse for dimensions, embed as PDF XObject. |
| **Instream SVG** | Real SVG DOM + real path renderer for `rect`, `line`, `circle`, `ellipse`, `polyline`, `polygon`, `path` with stroke, fill, stroke-width, transforms. No gradients, filters, text-in-SVG, clip paths. |
| **Output format** | Real PDF 1.4 on disk. |
| **Validation** | Tier 1 golden files (byte-exact regression) + Tier 2 Python script comparing structural features against Java FOP. |
| **AFM source** | Vendored directly in `benchmarks/c-fop/fonts/` (14 files, ~50 KB total, committed to git). Apache FOP 2.x does not ship `.afm` files — it compiles width metrics into Java `.class` files — so the canonical Adobe Base14 AFMs are checked in instead. Same approach as how c-zxing vendors `stb_image.h`. |

## 4. Architecture — Java package → C file mapping

The port mirrors Apache FOP's Java package structure so that, for any implementation question, a C file has a direct Java counterpart to read alongside it.

| Java package (Apache FOP 2.8) | C translation unit | Role |
|---|---|---|
| `org.apache.fop.apps.Fop`, `org.apache.fop.cli.Main` | `fop.{c,h}` | Entry point, CLI, per-file driver loop |
| `org.apache.fop.xml` (Xerces SAX) | `xml_parser.{c,h}` | Namespace-aware XML parser; emits start/end-element + text events |
| `org.apache.fop.fo.FOTreeBuilder`, `org.apache.fop.fo.FONode`, `org.apache.fop.fo.flow.*`, `org.apache.fop.fo.pagination.*` | `fo_tree.{c,h}` | SAX handler that builds the FO tree; one struct type per FO element |
| `org.apache.fop.fo.properties.*`, `org.apache.fop.fo.expr.*` | `fo_properties.{c,h}` | ~120 property types, CSS-like value parsing, inheritance lookup |
| `org.apache.fop.layoutmgr.BlockLayoutManager`, `BlockContainerLayoutManager` | `layout_block.{c,h}` | Block-level stacking, margins, spacing |
| `org.apache.fop.layoutmgr.inline.*`, `LineLayoutManager` | `layout_inline.{c,h}` | Inline stacking + Knuth-Plass line breaker |
| `org.apache.fop.layoutmgr.table.*` | `layout_table.{c,h}` | Column-width resolution, row/cell building, row/column spanning |
| `org.apache.fop.layoutmgr.list.*` | `layout_list.{c,h}` | list-block, list-item-label, list-item-body |
| `org.apache.fop.layoutmgr.PageSequenceLayoutManager`, `AreaTreeHandler`, `org.apache.fop.area.*` | `layout_page.{c,h}` | Page/region resolution, area tree root, page breaking |
| `org.apache.fop.fonts.*`, `org.apache.fop.fonts.type1.AFMParser` | `fonts_afm.{c,h}` | AFM parser, font registry, glyph width lookup |
| PNG via `javax.imageio` / xmlgraphics-commons | `image_png.{c,h}` | zlib-based PNG decoder (IHDR/IDAT, RGB/RGBA/grayscale) |
| JPEG via `javax.imageio` | `image_jpeg.{c,h}` | JPEG decode via system libjpeg |
| `org.apache.fop.image.loader.batik.*` + `org.apache.batik.dom.svg.*` | `svg_parser.{c,h}` | SVG DOM builder (uses `xml_parser.c`) |
| `org.apache.batik.bridge.*`, `org.apache.batik.gvt.renderer.*` | `svg_render.{c,h}` | SVG → PDF content stream operators |
| `org.apache.fop.render.pdf.PDFRenderer`, `org.apache.fop.pdf.*` | `pdf_writer.{c,h}` | PDF object model, xref, streams, output serialization |
| (shared) | `alloc_track.c` | Shared allocation counters (reused from other ports) |

**Module dependency graph** (no cycles):

```
                          fop.c
                            │
                 ┌──────────┼──────────────┐
                 ▼          ▼              ▼
           xml_parser   fo_properties   pdf_writer
                 │          ▲              ▲
                 ▼          │              │
             fo_tree ───────┘              │
                 │                         │
                 ▼                         │
      ┌─────────┼─────────┬──────────┐     │
      ▼         ▼         ▼          ▼     │
 layout_block layout_  layout_    layout_  │
              inline    table      list    │
      └─────────┴─────────┴──────────┘     │
                 │                         │
                 ▼                         │
            layout_page ──────────────────►│
                 │                         │
                 ▼                         │
          fonts_afm (read by layout_*)     │
                                           │
      image_png ──► image_jpeg ────────────┤
                                           │
      svg_parser ──► svg_render ───────────┘
```

**Directory layout:**

```
benchmarks/c-fop/
├── Makefile
├── benchmark.sh
├── fop.h, fop.c
├── alloc_track.c
├── xml_parser.{h,c}
├── fo_tree.{h,c}
├── fo_properties.{h,c}
├── layout_block.{h,c}
├── layout_inline.{h,c}
├── layout_table.{h,c}
├── layout_list.{h,c}
├── layout_page.{h,c}
├── fonts_afm.{h,c}
├── image_png.{h,c}
├── image_jpeg.{h,c}
├── svg_parser.{h,c}
├── svg_render.{h,c}
├── pdf_writer.{h,c}
├── test_xml_parser_main.c
├── test_fo_tree_main.c
├── test_properties_main.c
├── test_layout_inline_main.c
├── test_layout_table_main.c
├── test_fonts_afm_main.c
├── test_pdf_writer_main.c
├── test_svg_main.c
├── test_image_main.c
├── test_fop_equivalence.py   # Tier 2: compare against Java FOP
├── tools/
│   └── check_golden.sh       # Tier 1: strict cmp of every golden artifact
├── fonts/                    # populated by `make setup-data`
├── data/                     # symlink to dacapo dat/fop/
└── golden/                   # Tier 1: committed byte-exact PDFs + stage dumps
```

## 5. Data structures

Design principle: **tagged structs, explicit ownership, millipoints for all lengths** (matching FOP's `int` millipoint convention — 1/1000 of a PostScript point — to avoid float rounding).

### 5.1 FO tree node

Tagged struct with a type enum and a union payload, mirroring FOP's `FONode` hierarchy:

```c
typedef enum {
    FO_ROOT, FO_LAYOUT_MASTER_SET, FO_SIMPLE_PAGE_MASTER,
    FO_REGION_BODY, FO_REGION_BEFORE, FO_REGION_AFTER,
    FO_REGION_START, FO_REGION_END,
    FO_PAGE_SEQUENCE, FO_FLOW, FO_STATIC_CONTENT,
    FO_BLOCK, FO_BLOCK_CONTAINER, FO_INLINE, FO_CHARACTER,
    FO_EXTERNAL_GRAPHIC, FO_INSTREAM_FOREIGN_OBJECT, FO_LEADER,
    FO_TABLE, FO_TABLE_HEADER, FO_TABLE_BODY, FO_TABLE_FOOTER,
    FO_TABLE_ROW, FO_TABLE_CELL, FO_TABLE_COLUMN,
    FO_LIST_BLOCK, FO_LIST_ITEM, FO_LIST_ITEM_LABEL, FO_LIST_ITEM_BODY,
    FO_BASIC_LINK, FO_MARKER, FO_RETRIEVE_MARKER,
    FO_PAGE_NUMBER, FO_PAGE_NUMBER_CITATION,
    FO_TEXT_NODE,        /* #PCDATA */
    FO_FOREIGN_NODE      /* SVG subtree inside instream-foreign-object */
} fo_node_type_t;

typedef struct fo_node {
    fo_node_type_t  type;
    struct fo_node *parent;
    struct fo_node *first_child;
    struct fo_node *last_child;
    struct fo_node *next_sibling;
    fo_property_set_t *props;
    union {
        struct { char *text; size_t len; } text;
        struct { char *master_name; } page_master;
        struct { char *master_ref; } page_sequence;
        struct { char *flow_name; }  flow;
        struct { char *src; int intrinsic_w; int intrinsic_h; } ext_graphic;
        struct { svg_node_t *dom; int intrinsic_w; int intrinsic_h; } svg;
        struct { int n_cols; int n_rows; } table;
    } u;
    int line, col;      /* source location */
} fo_node_t;
```

### 5.2 Property set

Sparse hash with parent chain for inheritance (mirrors FOP's `PropertyList`):

```c
typedef enum {
    PROP_FONT_FAMILY, PROP_FONT_SIZE, PROP_FONT_WEIGHT, PROP_FONT_STYLE,
    PROP_COLOR, PROP_BACKGROUND_COLOR,
    PROP_MARGIN_TOP, PROP_MARGIN_BOTTOM, PROP_MARGIN_LEFT, PROP_MARGIN_RIGHT,
    PROP_PADDING_TOP, /* ... */
    PROP_BORDER_BEFORE_STYLE, /* ... */
    PROP_TEXT_ALIGN, PROP_LINE_HEIGHT, PROP_LINE_STACKING_STRATEGY,
    PROP_SPACE_BEFORE, PROP_SPACE_AFTER,
    PROP_START_INDENT, PROP_END_INDENT,
    PROP_KEEP_TOGETHER, PROP_KEEP_WITH_NEXT,
    PROP_TABLE_LAYOUT, PROP_COLUMN_WIDTH,
    PROP_PROVISIONAL_DISTANCE_BETWEEN_STARTS, PROP_PROVISIONAL_LABEL_SEPARATION,
    /* ~120 total */
    PROP__COUNT
} prop_id_t;

typedef enum { PVAL_LENGTH, PVAL_INT, PVAL_ENUM, PVAL_COLOR, PVAL_STRING, PVAL_PERCENT } prop_kind_t;

typedef struct {
    prop_kind_t kind;
    union {
        int32_t  length_mpt;     /* millipoints */
        int32_t  i;
        int32_t  enum_val;
        uint32_t rgba;
        char    *s;
        int32_t  percent_num;    /* numerator of percent/1000 */
    } v;
} prop_value_t;

typedef struct fo_property_set {
    struct { prop_id_t id; prop_value_t val; } *slots;
    size_t n_slots, n_used;
    struct fo_property_set *parent;  /* inheritance fallback */
} fo_property_set_t;

prop_value_t fo_props_get(const fo_property_set_t *p, prop_id_t id);
void         fo_props_set(fo_property_set_t *p, prop_id_t id, prop_value_t v);
```

### 5.3 Area tree (output of layout)

```c
typedef enum {
    AREA_PAGE, AREA_REGION, AREA_BLOCK, AREA_LINE, AREA_INLINE,
    AREA_TEXT, AREA_SPACE, AREA_IMAGE, AREA_FOREIGN, AREA_LEADER, AREA_VIEWPORT
} area_type_t;

typedef struct area {
    area_type_t type;
    int32_t x, y, w, h;       /* millipoints, origin = top-left of parent */
    area_trait_t *traits;     /* colors, borders, fonts */
    struct area *parent;
    struct area *first_child;
    struct area *next_sibling;
    union {
        struct { char *utf8; size_t len; font_t *font; int32_t baseline_y; } text;
        struct { image_t *img; } image;
        struct { svg_node_t *dom; } foreign;
    } u;
} area_t;
```

### 5.4 Knuth-Plass line breaking

Mirrors FOP's `BreakingAlgorithm.java`:

```c
typedef enum { KNUTH_BOX, KNUTH_GLUE, KNUTH_PENALTY } knuth_kind_t;

typedef struct {
    knuth_kind_t kind;
    int32_t width;        /* millipoints */
    int32_t stretch;      /* glue only */
    int32_t shrink;       /* glue only */
    int32_t penalty;      /* penalty only */
    bool    flagged;      /* penalty only (hyphen) */
    fo_node_t *source;    /* back-pointer */
    int32_t    source_offset;
} knuth_elem_t;

typedef struct {
    knuth_elem_t *elems;
    size_t n_elems, cap;
} knuth_seq_t;

typedef struct line_break {
    size_t elem_index;
    int32_t fitness;   /* 0..3: tight, decent, loose, very loose */
    int32_t demerit;
    int32_t total_width;
    struct line_break *prev;
} line_break_t;
```

### 5.5 Font (AFM-loaded)

```c
typedef struct font {
    char    *family;
    char    *full_name;
    bool     bold, italic;
    int32_t  units_per_em;
    int32_t  ascender, descender, cap_height, x_height;
    int32_t  bbox[4];
    struct { int32_t codepoint; int32_t width; } *widths;
    size_t   n_widths;
    struct { uint32_t cp1, cp2; int32_t kern; } *kerns;
    size_t   n_kerns;
} font_t;

typedef struct font_registry {
    font_t **fonts;
    size_t   n_fonts;
} font_registry_t;

font_t *font_lookup(const font_registry_t *, const char *family, bool bold, bool italic);
int32_t font_char_width(const font_t *, uint32_t codepoint);
int32_t font_kern(const font_t *, uint32_t cp1, uint32_t cp2);  /* Phase 2+ */
```

**Phase 1 simplification:** kerning pairs are loaded but not exposed via `font_kern()` — Phase 1's placeholder layout ignores kerning entirely. Phase 2+ adds `font_kern()` and the Knuth-Plass line breaker consults it. This matches FOP's default behavior, which only honors kerning when explicitly enabled.

### 5.6 PDF object model

```c
typedef enum {
    PDFOBJ_NULL, PDFOBJ_BOOL, PDFOBJ_INT, PDFOBJ_REAL, PDFOBJ_NAME,
    PDFOBJ_STRING, PDFOBJ_ARRAY, PDFOBJ_DICT, PDFOBJ_STREAM, PDFOBJ_REF
} pdf_obj_kind_t;

typedef struct pdf_obj {
    pdf_obj_kind_t kind;
    union {
        bool    b;
        int64_t i;
        double  r;
        struct { char *s; size_t len; } name_or_string;
        struct { struct pdf_obj **items; size_t n; } arr;
        struct { char **keys; struct pdf_obj **vals; size_t n; } dict;
        struct { struct pdf_obj *dict; uint8_t *bytes; size_t len; bool compressed; } stream;
        struct { uint32_t obj_num; uint16_t gen; } ref;
    } u;
} pdf_obj_t;

typedef struct pdf_doc {
    pdf_obj_t **indirect_objs;
    size_t      n_indirect;
    uint32_t   *xref_offsets;
    pdf_obj_t  *root;
    pdf_obj_t  *pages;
    font_registry_t *fonts;
} pdf_doc_t;
```

### 5.7 Image and SVG

```c
typedef struct image {
    enum { IMG_PNG, IMG_JPEG, IMG_SVG } kind;
    int32_t  width, height;
    int32_t  dpi_x, dpi_y;
    uint8_t *pixels;
    size_t   pixel_bytes;
    enum { CS_GRAY, CS_RGB, CS_RGBA } colorspace;
    int32_t  bits_per_component;
    uint8_t *file_bytes;
    size_t   file_len;
    svg_node_t *svg_dom;
} image_t;

typedef enum {
    SVG_SVG, SVG_G, SVG_RECT, SVG_LINE, SVG_CIRCLE, SVG_ELLIPSE,
    SVG_POLYLINE, SVG_POLYGON, SVG_PATH, SVG_TEXT, SVG_DEFS, SVG_USE
} svg_node_type_t;

typedef struct svg_node {
    svg_node_type_t type;
    struct svg_node *parent, *first_child, *next_sibling;
    double x, y, w, h, cx, cy, r, rx, ry;
    svg_path_cmd_t *path_cmds; size_t n_path_cmds;
    svg_style_t style;
    double transform[6];
    struct { char *k; char *v; } *attrs; size_t n_attrs;
} svg_node_t;
```

## 6. Pipeline data flow

### 6.1 Top-level driver

```
main(argc, argv)
 └─> fop_run(config)
      └─> for each .fo file in input list:
           ├─ fop_process_file(path, output_dir)
           │   ├─ (1) xml_parse_file(path)                → SAX events
           │   ├─ (2) fo_tree_build(events)                → fo_node_t *root
           │   ├─ (3) fo_properties_resolve(root)          → root (bound)
           │   ├─ (4) layout_page_sequence(root)           → area_t *tree_root
           │   ├─ (5) pdf_render_area_tree(tree_root)      → pdf_doc_t *doc
           │   ├─ (6) pdf_write_to_file(doc, out_path)     → .pdf on disk
           │   └─ (7) per-stage free in reverse order
           └─ log_file_done(path, timings)
```

Each `.fo` file is processed independently. At end of stage 7, every allocation for that file is freed (except the global font cache). Per-file allocation counters are reported before the next file starts.

### 6.2 Stage contracts

**Stage 1 — XML parse (`xml_parser.c`).** SAX-style, not DOM. Namespace-aware: tracks `xmlns` bindings via a stack, resolves `fo:` and `svg:` prefixes to canonical URIs, interns `(URI, local-name)` pairs. Forked from `c-xalan/xml_parser.c` (no shared library — follows existing repo convention) with added namespace stack, entity resolution, interning, stricter attribute handling.

**Stage 2 — FO tree build (`fo_tree.c`).** SAX handler. On `START_ELEM`: allocate a `fo_node_t`, link under `current->last_child`, parse attributes into `props` via `fo_properties.c`, push as new current. On `END_ELEM`: pop current to parent, optionally run a per-type validator. On `TEXT`: allocate `FO_TEXT_NODE`. SVG subtrees inside `fo:instream-foreign-object` are built by handing SAX events to `svg_parser.c`.

**Stage 3 — Property resolution (`fo_properties.c`).** FOP's `bind()` pass. Expands shorthands (`margin: 10pt 5pt` → four props), resolves `inherit` by walking parent chain, evaluates percentages against containing-block reference areas (needs a first pass for page geometry), applies initial values. Bottom-up walk.

**Stage 4 — Layout (`layout_*.c`).** Heaviest stage. `layout_page.c` drives: resolve `simple-page-master` → page geometry, create `PageViewportArea`, call `layout_block_list` for each flow's children, break pages when region fills. Block children dispatch to `layout_block.c`, `layout_table.c`, `layout_list.c` as appropriate.

Inline layout runs Knuth-Plass in `layout_inline.c`:
```
(a) Walk inline children, flatten to Knuth elements:
     - character → KNUTH_BOX (width = font_char_width)
     - space     → KNUTH_GLUE
     - break opportunity → KNUTH_PENALTY
     - fo:leader → glue with large stretch
(b) Run Knuth-Plass dynamic programming:
     - active breakpoint list starts with paragraph start
     - for each feasible line ending: compute adjustment ratio, fitness,
       demerit; add active node; prune beyond threshold
     - backtrack from last active → sequence of breaks
(c) Walk chosen breaks, emit LineAreas containing TextAreas/InlineAreas
```

Table layout (`layout_table.c`): two-pass — column widths from `column-width` + content min/max, then row layout with `number-columns-spanned` / `number-rows-spanned` and border collapsing.

Pagination: when a region fills, `layout_page_sequence` creates a new `PageArea` and continues. `keep-together` / `keep-with-next` / widow-orphan constraints cause earlier blocks to rewind and re-lay on the next page (a source of allocation churn that we mirror).

**Stage 5 — PDF rendering (`pdf_writer.c` + helpers).** `pdf_doc_new()` → catalog + pages tree. For each `PageArea`: create `/Page` dict, walk page's area subtree emitting content-stream operators (`BT`/`ET` for text runs, `Tf`/`Td`/`Tj`, `re`/`S`/`f` for borders/backgrounds, `Do` for images, SVG → `svg_render_to_content_stream()`). Build `/Resources` with fonts/images used.

**Stage 6 — PDF serialization.** Write `%PDF-1.4\n` header, each indirect object (recording byte offsets), xref table from recorded offsets, trailer dict with `/Root`, `startxref`, `%%EOF`.

**Stage 7 — Cleanup.** No per-file arena (ownership graph has font pointers that outlive per-file areas). Each module exposes `*_free_recursive()`. Called in reverse pipeline order. Fonts in `font_registry` persist across files (mirrors FOP's font cache) and are freed only at process exit.

### 6.3 Per-stage allocation attribution

```
Stage               Allocs     Bytes       % total
xml_parse           ...        ...         ...
fo_tree             ...        ...         ...
fo_properties       ...        ...         ...
layout              ...        ...         ...
pdf_render          ...        ...         ...
pdf_write           ...        ...         ...
```

Six stages total, matching the `FOP_STAGE_*` constants defined in §7.4. Enabled via `--alloc-stats`. Lets us compare c-fop's per-stage shape against Java FOP's shape (from Elephant Tracks with method-scope tagging) to catch stages that are wildly off.

## 7. Error handling and memory discipline

### 7.1 Ownership model

Every struct has exactly one owner, attached to a parent in a tree:

| Struct | Owner |
|---|---|
| `fo_node_t` | Parent `fo_node_t`; root owned by `fop_process_file` stack |
| `fo_property_set_t` | Its `fo_node_t` |
| `prop_value_t` (owning strings) | Its containing `fo_property_set_t` |
| `area_t` | Parent `area_t`; root owned by `fop_process_file` stack |
| `pdf_obj_t` indirect | `pdf_doc_t` via `indirect_objs[]` |
| `pdf_obj_t` inline | Containing object |
| `font_t` | Global `font_registry_t` (not per-file) |
| `image_t` | Per-document `image_cache_t`; freed at end of file |
| `svg_node_t` | Parent `svg_node_t`; root owned by `fo_node_t` foreign payload |
| `knuth_seq_t` | Line layout stack frame; freed after paragraph lays out |

Ownership transfers are explicit in function signatures by naming convention:

```c
/* Takes ownership of 'name'. Frees on failure. */
void pdf_dict_set_owning(pdf_obj_t *dict, char *name, pdf_obj_t *val);

/* Does NOT take ownership. */
void pdf_dict_set_borrowed(pdf_obj_t *dict, const char *name, pdf_obj_t *val);
```

### 7.2 Error propagation

Status enum + `error_context_t` with human-readable messages. No exceptions, no `longjmp`.

```c
typedef enum {
    FOP_OK = 0,
    FOP_ERR_IO, FOP_ERR_XML_SYNTAX, FOP_ERR_FO_INVALID, FOP_ERR_FO_UNSUPPORTED,
    FOP_ERR_LAYOUT, FOP_ERR_FONT_NOT_FOUND, FOP_ERR_IMAGE_DECODE,
    FOP_ERR_PDF_INTERNAL, FOP_ERR_OOM, FOP_ERR_SVG_SYNTAX
} fop_status_t;

typedef struct error_context {
    char        message[512];
    int         line, col;
    const char *file_path;
    const char *stage;
    fop_status_t last_status;
} error_context_t;
```

Every public module function takes `error_context_t *ec` and returns `fop_status_t`. On non-OK return, `*out` is NULL, `ec` is populated, and any partial allocations are freed — no half-constructed objects escape.

### 7.3 Failure-safe construction idiom

```c
fop_status_t fo_tree_build(xml_event_stream_t *s, fo_node_t **out, error_context_t *ec) {
    fo_node_t *root = NULL;
    fo_builder_t bld = {0};
    fop_status_t st;

    root = fo_node_new(FO_ROOT);
    if (!root) { st = FOP_ERR_OOM; goto fail; }
    bld.root = bld.current = root;

    st = xml_event_stream_drive(s, fo_builder_on_event, &bld, ec);
    if (st != FOP_OK) goto fail;

    if (bld.current != root) {
        fop_set_error(ec, FOP_ERR_XML_SYNTAX, "fo_tree", 0, 0, "unclosed elements");
        st = FOP_ERR_XML_SYNTAX; goto fail;
    }

    *out = root;
    return FOP_OK;

fail:
    fo_node_free_recursive(root);   /* NULL-safe */
    *out = NULL;
    return st;
}
```

All `*_free_recursive` functions are NULL-safe.

### 7.4 Tracked allocation + per-stage counters

All production code uses `TRACKED_*` macros from `alloc_track.c`. No direct `malloc`/`free` outside the tracker. Each module additionally uses `STAGE_MALLOC(stage_id, sz)` for per-stage bookkeeping:

```c
#define FOP_STAGE_XML      0
#define FOP_STAGE_FO_TREE  1
#define FOP_STAGE_PROPS    2
#define FOP_STAGE_LAYOUT   3
#define FOP_STAGE_RENDER   4
#define FOP_STAGE_PDF      5
#define FOP_STAGE__COUNT   6

extern long stage_alloc_count[FOP_STAGE__COUNT];
extern long stage_alloc_bytes[FOP_STAGE__COUNT];

static inline void *stage_malloc(int stage, size_t sz) {
    void *p = TRACKED_MALLOC(sz);
    if (p && track_allocs) {
        stage_alloc_count[stage]++;
        stage_alloc_bytes[stage] += (long)sz;
    }
    return p;
}
#define STAGE_MALLOC(stage, sz) stage_malloc((stage), (sz))
```

Zero runtime cost when `track_allocs == 0`.

### 7.5 Leak detection

`fop.c` checks `alloc_count - free_count == 0` after each file's cleanup. Non-zero delta prints a warning; `--strict-leaks` promotes it to fatal.

### 7.6 Unsupported constructs

FO elements/attributes we can parse but don't implement: log once per element type (bitset dedupe), treat as zero-size block. `--strict` flag makes any unsupported element fatal.

### 7.7 Unrecoverable errors

Two only:
1. OOM — log, abort current file, continue with next.
2. Assertion failure (internal consistency) — `assert()` in debug, log + skip file in release.

Never aborts the process; partial-completion data is useful for diagnosis.

### 7.8 Global state

Only the font registry persists across files. Everything else is stack-local or passed explicitly. Per-file allocation state is clean.

## 8. CLI and build integration

### 8.1 CLI

```
Usage: fop [options]

Size / workload:
  -s, --size {small|default|large}   Input size (default: small)
      --input FILE                   Process a single .fo file
      --input-dir DIR                Process all .fo files in DIR
  -n, --iterations N                 Iterations (default: 1)
  -t, --threads N                    Worker threads (default: 1)

Paths:
  -o, --output-dir DIR               Output dir for PDFs (default: ./scratch)
  -F, --fonts-dir DIR                AFM font dir (default: ./fonts)
  -D, --data-dir DIR                 DaCapo data dir (default: ./data)

Measurement / validation:
      --alloc-stats                  Total + per-stage alloc counters
      --per-file-stats               Timing + alloc per input file
      --dump-stages                  Write <file>.tree.txt and .areas.txt
      --checksum                     Print FNV-1a checksum of each PDF
      --strict                       Fail on any unsupported element/prop
      --strict-leaks                 Abort if per-file leak delta != 0
      --no-compress                  PDF streams uncompressed (for golden diffing)

Other:
      --help, --version
```

**Size mapping:**
- `small` → `./data/alignment.fo` only
- `default` → all 54 `.fo` files in `./data/`
- `large` → error unless `--input-dir` is also given

**Threading:** per-file work queue with atomic index cursor (same idiom as c-sunflow's tile cursor). Font registry is read-only after startup, so no locking. Per-file counters aggregate under a single mutex at end.

### 8.2 Makefile

Follows c-xalan / c-pmd pattern:

```make
CC       ?= cc
CFLAGS   ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes
LDLIBS   ?= -lz -ljpeg -lm -lpthread

SRC_CORE = fop.c alloc_track.c xml_parser.c \
           fo_tree.c fo_properties.c \
           layout_block.c layout_inline.c layout_table.c \
           layout_list.c layout_page.c \
           fonts_afm.c image_png.c image_jpeg.c \
           svg_parser.c svg_render.c pdf_writer.c

OBJ_CORE = $(SRC_CORE:.c=.o)

TESTS = test_xml_parser_main test_fo_tree_main test_properties_main \
        test_layout_inline_main test_layout_table_main \
        test_fonts_afm_main test_pdf_writer_main \
        test_svg_main test_image_main

all: fop

fop: $(OBJ_CORE)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

test-unit: $(TESTS)
	@for t in $(TESTS); do echo "==> $$t"; ./$$t || exit 1; done

test-integration: fop
	./fop -s small --output-dir scratch --dump-stages
	python3 test_fop_equivalence.py --size small

test-golden: fop
	./tools/check_golden.sh

test: test-unit test-golden test-integration

setup-data:
	@mkdir -p scratch golden
	@n=$$(ls fonts/*.afm 2>/dev/null | wc -l | tr -d ' '); \
	 if [ "$$n" -lt 14 ]; then \
	   echo "ERROR: expected >=14 AFMs in fonts/, found $$n"; exit 1; \
	 fi; \
	 echo "Found $$n AFM files in fonts/."
	@if [ ! -e data ]; then ln -s ../dacapo-23.11-MR2-chopin/dat/fop data; fi

include ../allocator-variants.mk
allocator-variants: fop_mimalloc fop_jemalloc fop_tcmalloc

clean:
	rm -f fop fop_mimalloc fop_jemalloc fop_tcmalloc $(OBJ_CORE) $(TESTS) *.o
	rm -rf scratch/*.pdf
```

**AFM source**: `fonts/` is a committed directory containing the 14 canonical Adobe Base14 AFM files (Courier, Helvetica, Times, Symbol, ZapfDingbats, plus bold/italic variants). Apache FOP 2.x does NOT ship AFMs in `fop.jar` — it compiles width tables into `.class` files — so vendoring the AFMs is necessary. The files are Adobe 1997-copyrighted and explicitly permitted for free redistribution; they are bundled the same way by Ghostscript, matplotlib/pdfcorefonts, and xmlgraphics-commons.

**Dependencies**: `zlib`, `libjpeg`, `libm`, `pthread`. All present by default on macOS and mainstream Linux distros.

### 8.3 benchmark.sh

```bash
#!/usr/bin/env bash
# Usage: benchmark.sh [size] [iterations] [threads]
set -euo pipefail

SIZE="${1:-small}"
ITERS="${2:-3}"
THREADS="${3:-1}"

DACAPO_JAR="../dacapo-23.11-MR2-chopin.jar"

echo "== Java FOP (DaCapo harness) =="
time java -jar "$DACAPO_JAR" -s "$SIZE" -n "$ITERS" fop

echo
echo "== c-fop =="
make -s setup-data >/dev/null 2>&1 || true
time ./fop -s "$SIZE" -n "$ITERS" -t "$THREADS" --alloc-stats

echo
echo "== Structural comparison =="
python3 test_fop_equivalence.py --size "$SIZE"
```

### 8.4 Repo wiring

- `benchmarks/C_BENCHMARKS.md` gets a c-fop row in the summary table plus a details subsection.
- No changes needed to `experiment.py`.

### 8.5 LOC budget (planning estimate)

| Module | Est. LOC |
|---|---|
| `fop.{h,c}` | 400 |
| `xml_parser.{h,c}` | 700 |
| `fo_tree.{h,c}` | 900 |
| `fo_properties.{h,c}` | 1,100 |
| `layout_block.{h,c}` | 500 |
| `layout_inline.{h,c}` | 1,400 |
| `layout_table.{h,c}` | 900 |
| `layout_list.{h,c}` | 350 |
| `layout_page.{h,c}` | 700 |
| `fonts_afm.{h,c}` | 500 |
| `image_png.{h,c}` | 450 |
| `image_jpeg.{h,c}` | 300 |
| `svg_parser.{h,c}` | 400 |
| `svg_render.{h,c}` | 700 |
| `pdf_writer.{h,c}` | 900 |
| Tests + Python harness | ~1,500 |
| **Total** | **~11,700** |

~2.5× the size of c-xalan, consistent with full 54-file coverage at algorithmic fidelity.

## 9. Testing and validation

### 9.1 Tier 0 — Per-module unit tests

| Test binary | Scope |
|---|---|
| `test_xml_parser_main` | Well-formed XML, namespaces, entities, CDATA, attributes, error cases |
| `test_fo_tree_main` | Element dispatch, parent/child linking, SVG handoff, unsupported warning |
| `test_properties_main` | Length/color parsing, shorthand expansion, inheritance, initial values |
| `test_layout_inline_main` | Knuth element gen, Knuth-Plass on canned paragraphs, leader |
| `test_layout_table_main` | Column resolution, row/cell packing, spanning, border collapsing |
| `test_fonts_afm_main` | AFM parsing, font lookup, glyph widths, kerning |
| `test_pdf_writer_main` | PDF object serialization, xref, round-trip |
| `test_svg_main` | SVG DOM, path command parsing, SVG-to-PDF-ops |
| `test_image_main` | PNG decode variants, JPEG SOFn dimension extraction |

~80–120 unit tests across binaries. Each asserts `alloc_count == free_count` at end of case.

### 9.2 Tier 1 — Golden files (byte-exact regression)

Primary regression gate. Committed under `c-fop/golden/`. Runs in CI on every commit.

**Artifacts per input file:**
```
golden/
├── alignment.fo.tree.txt    # FO tree after parse + property resolution
├── alignment.fo.areas.txt   # Area tree after layout
├── alignment.fo.pdf.meta    # PDF structural summary
├── alignment.fo.pdf         # Byte-exact PDF (uncompressed for diffability)
...
```

**Stage dump format** — deterministic, diff-friendly:

```
# alignment.fo.tree.txt
root
├── layout-master-set
│   └── simple-page-master name="one"
│       └── region-body margin-top=25pt margin-bottom=25pt margin-left=20pt margin-right=20pt
├── page-sequence master-reference="one"
│   └── flow flow-name="xsl-region-body"
│       ├── block
│       │   ├── inline font-weight=bold
│       │   │   └── text "Ex 1:"
│       │   └── text " This is a longer line..."
```

No addresses, no timestamps, no iteration counts.

**PDF determinism**: object numbers in traversal order (not hashmap order), `%.4f` canonical float formatting, no `/CreationDate`, content streams uncompressed in golden builds (`--no-compress`).

`.pdf.meta` sidecar: text file with object count, page count, font list, size range — the first thing a reviewer checks when a golden changes.

**Workflow:**
```bash
# Initial / intentional regeneration
./fop -s default --dump-stages --no-compress --output-dir golden/
make golden-regen

# CI check
make test-golden   # strict cmp on each artifact; first ~50 diff bytes on failure
```

### 9.3 Tier 2 — Java FOP structural equivalence

Informational correctness check. Python script `test_fop_equivalence.py`. Not in CI by default (needs Java + DaCapo jar); run locally via `make test-integration` and in `benchmark.sh`.

**Per file:**
```
for each .fo file in the size's input list:
    java -jar fop.jar -fo <file> -pdf <out>.java.pdf
    ./fop --input <file> --output-dir scratch/cfop/
    java_feat = extract_features(java_pdf)
    c_feat    = extract_features(c_pdf)
    compare(java_feat, c_feat, tolerance)
```

**Features extracted** via a pure-Python PDF reader (~200–500 lines, no pip deps):
1. Page count
2. Text strings per page, in order (from `BT…ET` / `Tj`,`TJ` operators)
3. Font names referenced (Base14 set)
4. Image count + dimensions (`/Width`×`/Height`)
5. PDF object count
6. Total content stream bytes

**Tolerances:**
- Page count, text strings, image count+dims, font set: **exact**
- Object count: **±20%**
- Content stream bytes: **±30%**

Example output:
```
$ python3 test_fop_equivalence.py --size small
alignment.fo
  pages:    java=1     c=1     OK
  strings:  java=47    c=47    OK (exact match)
  fonts:    java={Helvetica,Helvetica-Bold}  c={Helvetica,Helvetica-Bold}  OK
  images:   java=0     c=0     OK
  objects:  java=14    c=12    OK (within 20%)
  stream:   java=3204  c=3818  OK (within 30%)

1/1 files match structurally. OVERALL: PASS
```

### 9.4 Tier 3 — Allocation profile sanity (not a gate)

`--alloc-stats` prints per-stage allocation counts and size histograms. Compared informally against DaCapo `stats-nominal.yml` (AOS=24, AOM=32, AOA=58) and against Elephant Tracks output from Java FOP. Never a regression gate — allocation counts are expected to diverge from Java in magnitude.

### 9.5 Test execution matrix

| Phase | Command | Wall time |
|---|---|---|
| Unit | `make test-unit` | seconds |
| Golden (Tier 1) | `make test-golden` | seconds |
| Integration | `make test-integration` | tens of seconds |
| Full | `make test` | under a minute |
| Full + Java comparison | `./benchmark.sh default 3 1` | minutes |

### 9.6 Out of scope for testing

- PDF visual pixel-diff
- Performance regression gates (timings are reported, not enforced)
- Thread-scheduler fuzzing

## 10. Open questions deferred to implementation plan

These are **not** design gaps — they are decisions that depend on reading actual FOP source during porting and don't block the design:

- **Which FOP version's source to mirror** — 2.8 is the default choice but if the DaCapo jar embeds an older FOP, we target that version's algorithms to keep structural comparison fair.
- **Knuth-Plass parameter values** — demerit weights, pre-tolerance threshold, hyphen penalty. Start with FOP's defaults; tune if golden output diverges.
- **Exact property list** — the ~120-property set is a spec goal; final count comes from enumerating properties used in the 54 input files plus FOP's initial-value table.
- **Default font fallback** — when an FO file references a non-Base14 font family, we fall back to Helvetica with a log warning. The fallback heuristic (bold/italic preservation) tracks FOP's.

## 11. Success criteria

The port is considered complete when:

1. **All 54 files process without errors** under `./fop -s default`.
2. **`make test` passes** (unit + golden + integration).
3. **Tier 2 structural comparison against Java FOP** passes on hard tolerances (page count, text strings, image count, font set) for ≥48 of 54 files; divergences on the remaining files are documented in `C_BENCHMARKS.md`.
4. **Allocation shape matches DaCapo's `stats-nominal.yml` profile** qualitatively (layout-stage-dominant, small-object-heavy).
5. **`benchmark.sh default 3 1` runs to completion** on a machine with Java + DaCapo jar present.
6. **Allocator variants build** (`make allocator-variants`) if mimalloc/jemalloc/tcmalloc are detected.
7. **`C_BENCHMARKS.md` updated** with c-fop row and details subsection.

## 12. Non-goals

- Byte-identical PDF output vs Apache FOP
- A general-purpose PDF library
- A general-purpose SVG rasterizer
- Font embedding (Type1/TrueType)
- Hyphenation dictionaries, bidirectional text, complex scripts
- Bookmark trees, page-number citations with forward references, advanced marker retrieval
- XSLT preprocessing (only raw `.fo` input supported)
