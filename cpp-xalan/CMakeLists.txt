# cpp-xalan — idiomatic C++ port of c-xalan's XSLT-subset engine.
# Mirrors DaCapo xalan: transform the DocBook XML corpus with xmlspec.xsl.
cmake_minimum_required(VERSION 3.16)

set(CPP_XALAN_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

# Engine libraries and executable are added incrementally by the port tasks.
# (No targets yet — subdir is guarded/valid so the tree still builds.)
