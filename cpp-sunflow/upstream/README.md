# Sunflow Upstream Reference

This directory records the upstream material used to build the C++ port.
The Java sources are not compiled by CMake; they are a transliteration
reference for the C++ implementation.

## Primary Source

- Project: Sunflow Global Illumination Rendering System
- Version: `0.07.2`
- Official source archive:
  `https://downloads.sourceforge.net/project/sunflow/sunflow-src/v0.07.2/sunflow-src-v0.07.2.zip`
- Local audit SHA-256:
  `66f260c40004eddf74d999e63329f36f9497116b2c8957c6600adb7fc6f96467`
- Upstream license: MIT
- Copyright: 2003-2007 Christopher Kulla

The source archive contains `janino.jar`, matching Sunflow's README statement
that Janino is its third-party embedded Java compiler dependency.

## DaCapo Packaged Artifacts

DaCapo `23.11-MR2-chopin` packages these jars for the benchmark:

- `jar/sunflow/sunflow-0.07.2.jar`
- `jar/lib/janino/janino-2.5.15.jar`

Checksums recorded by DaCapo:

```text
c4294ac4e3f0da028271f7b893333800 jar/lib/janino/janino-2.5.15.jar
cdc06bc353e02abf4ad175028f77788d jar/sunflow/sunflow-0.07.2.jar
```

## Notes For Implementers

- Use the official `0.07.2` source archive for method bodies.
- Use the DaCapo jar bytecode when the source archive and packaged bytecode
  disagree.
- The GitHub mirror at `https://github.com/skrat/sunflow` is useful for
  browsing, but its default branch is `v0.07.3`-era code and is not the
  authoritative source for DaCapo `sunflow`.
