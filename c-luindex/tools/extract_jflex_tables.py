#!/usr/bin/env python3
"""Extract JFlex packed state-machine tables from StandardTokenizerImpl.java
and emit a C header with equivalent u""-literal char16_t arrays.

Java string escapes (\\N octal, \\uXXXX) are already C-compatible inside a
u"" literal, so extraction is textual — no escape rewriting. Adjacent-literal
concatenation replaces Java's `+` joiner.
"""
import re
import sys
from pathlib import Path

JAVA = Path(
    "vendor/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/"
    "analysis/standard/StandardTokenizerImpl.java"
)
OUT = Path("std_tokenizer_impl_tables.h")

# Unpacked-array sizes (from `new int[N]` in each zzUnpack* method).
UNPACKED_SIZES = {
    "ZZ_CMAP_TOP":     4352,
    "ZZ_CMAP_BLOCKS": 35328,
    "ZZ_ACTION":         59,
    "ZZ_ROWMAP":         59,
    "ZZ_TRANS":        1537,
    "ZZ_ATTRIBUTE":      59,
}

# Names of the packed-string constants in source order.
PACKED = [
    "ZZ_CMAP_TOP_PACKED_0",
    "ZZ_CMAP_BLOCKS_PACKED_0",
    "ZZ_ACTION_PACKED_0",
    "ZZ_ROWMAP_PACKED_0",
    "ZZ_TRANS_PACKED_0",
    "ZZ_ATTRIBUTE_PACKED_0",
]


def extract_packed(src, name):
    """Locate `private static final String NAME = "..."+"..."...;` and
    return the list of string-literal bodies (without surrounding quotes)."""
    # Match: private static final String NAME =\s* "BODY1"+\s*"BODY2"+\s* ... ;
    pat = re.compile(
        r'private\s+static\s+final\s+String\s+' + re.escape(name) +
        r'\s*=\s*(.*?);',
        re.DOTALL,
    )
    m = pat.search(src)
    if not m:
        raise SystemExit(f"FAIL: could not locate {name}")
    body = m.group(1)
    # Extract every "..."  (Java has no raw strings; backslashes escape)
    # We cannot use a naive regex because `"` inside the literal would be
    # escaped as `\"` — but these packed strings don't contain quotes, so
    # a straightforward "[^"]*" works for this case. Assert no `\"` to be safe.
    assert '\\"' not in body, f"{name} contains escaped quote"
    chunks = re.findall(r'"([^"]*)"', body)
    if not chunks:
        raise SystemExit(f"FAIL: no string chunks in {name}")
    return chunks


def emit_c_array(name, chunks, unpacked_size):
    out = [f"/* {name} — from StandardTokenizerImpl.java 9.7.0 */"]
    out.append(f"static const char16_t {name}[] =")
    for i, c in enumerate(chunks):
        # Each chunk is already C-compatible inside u"".
        terminator = ";" if i == len(chunks) - 1 else ""
        out.append(f'    u"{c}"{terminator}')
    out.append("")
    # Also emit the unpacked length for the downstream array dimension.
    out.append(f"#define {name.replace('_PACKED_0', '')}_UNPACKED_LEN {unpacked_size}")
    out.append("")
    return "\n".join(out)


def main():
    src = JAVA.read_text()

    # ZZ_LEXSTATE[] — trivial array literal
    m = re.search(
        r'private\s+static\s+final\s+int\s+ZZ_LEXSTATE\s*\[\]\s*=\s*\{\s*([^}]*)\}',
        src,
    )
    assert m, "ZZ_LEXSTATE missing"
    lexstate_body = m.group(1).strip()

    header = [
        "/* std_tokenizer_impl_tables.h",
        " *",
        " * Mechanically extracted from Lucene 9.7.0",
        " *   lucene/core/.../analysis/standard/StandardTokenizerImpl.java",
        " * by tools/extract_jflex_tables.py — do NOT hand-edit.",
        " *",
        " * Upstream: Apache License, Version 2.0.",
        " */",
        "#ifndef STD_TOKENIZER_IMPL_TABLES_H",
        "#define STD_TOKENIZER_IMPL_TABLES_H",
        "",
        '#include "lucene_chars.h"  /* char16_t, portable */',
        "#include <stdint.h>",
        "",
        "/* Initial zzBuffer size (from `private int ZZ_BUFFERSIZE = 255;`). */",
        "#define ZZ_BUFFERSIZE 255",
        "",
        f"static const int32_t ZZ_LEXSTATE[] = {{ {lexstate_body} }};",
        "",
    ]

    for name in PACKED:
        chunks = extract_packed(src, name)
        # Map each packed name to its unpacked size key.
        unpacked_key = name.replace("_PACKED_0", "")
        unpacked_size = UNPACKED_SIZES[unpacked_key]
        header.append(emit_c_array(name, chunks, unpacked_size))

    header.append("#endif /* STD_TOKENIZER_IMPL_TABLES_H */")
    header.append("")  # trailing newline
    OUT.write_text("\n".join(header))
    print(f"Wrote {OUT} ({OUT.stat().st_size} bytes)")
    for name in PACKED:
        chunks = extract_packed(src, name)
        total = sum(len(c) for c in chunks)
        print(f"  {name}: {len(chunks)} chunks, {total} Java char units")


if __name__ == "__main__":
    main()
