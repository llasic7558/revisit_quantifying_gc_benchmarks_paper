# c-xalan: C Implementation of DaCapo xalan

## Purpose

C implementation of the DaCapo xalan benchmark. Xalan has the highest GC time of any DaCapo benchmark (78% at 2X heap), 6,682 bytes/usec allocation rate, and 7,638% heap size sensitivity. Parses XML into DOM, applies XSLT transformation, serializes HTML output. Repeats N times with thread parallelism.

## Architecture

XML parser → DOM tree, XSLT parser → template list, transform engine matches templates against DOM nodes and builds result tree, serializer outputs HTML. Each repetition parses XML fresh, transforms, serializes, and frees — maximizing alloc/free churn.

## Files

- `xalan.h` — DOM/XSL types, prototypes, alloc tracking macros
- `xalan.c` — Main: CLI, presets, threading, timing
- `xml_parser.c` — Recursive descent XML → DOM tree
- `xsl_parser.c` — Parse XSLT stylesheet into template list
- `xsl_transform.c` — Template matching + result tree building
- `xml_serialize.c` — DOM → HTML string
- `alloc_track.c` — Copy from c-luindex

## Size Presets

| Size | Reps | Files | Total transforms |
|------|------|-------|-----------------|
| small | 2 | 18 | 36 |
| default | 512 | 18 | 9,216 |
| large | 8192 | 18 | 147,456 |

## XSLT Subset

template match, apply-templates, value-of, for-each, if, choose/when/otherwise, attribute, text, literal result elements. Simple XPath: element names, child axis, @attr, text(), predicates.
