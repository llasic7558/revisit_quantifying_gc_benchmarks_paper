# cpp-lusearch Fixtures

The generated `dacapo_small/` Lucene index is intentionally not committed.
It is copied from the locally extracted DaCapo suite and is large enough to
make ordinary Git pushes unreliable.

To regenerate the fixture from the repo root:

```bash
bash cpp-lusearch/test_fixtures/build_fixture.sh
```

Prerequisite layout:

```text
dacapo-23.11-MR2-chopin/
```

The script also regenerates `dacapo_small.queries.txt` and
`dacapo_small.java.expected.tsv` from the local DaCapo data.
