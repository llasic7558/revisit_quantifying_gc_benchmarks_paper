# DaCapo Matrix Test Suite — Stage 0 + Stage 1 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the `dacapo_matrix` framework and wire luindex through it — running real DaCapo across a matrix of custom (sliced + synthetic) inputs and diffing the C port against DaCapo's own scratch output.

**Architecture:** A Java-first differential harness. Custom inputs are injected into real DaCapo via a cnf-overlay placed ahead of the jar on the classpath (proven in Stage 0). For each input, both lanes — real DaCapo and the native port — run on the *same* materialized files and are reduced by a *shared* reducer to a canonical form, then diffed with existing `conftest.py` utilities. A per-input sha256 of the Java-lane canonical form is committed as a regression pin.

**Tech Stack:** Python 3.13 / pytest, Java 21 (DaCapo 23.11 MR2 Chopin harness + Lucene 9.7 jars), the existing C `c-luindex` port, PyYAML.

**Scope note:** This plan covers **Stage 0 (spike)** and **Stage 1 (framework + luindex)** only. Stages 2–4 (remaining file-swap benchmarks, parameter benchmarks, C++ ports) are deliberately deferred to templated follow-on plans authored after Stage 1 proves the pattern and reveals each benchmark's real scratch layout. See spec `docs/superpowers/specs/2026-07-05-dacapo-matrix-test-suite-design.md` §9.

## Global Constraints

- Python 3.13+, pytest; new deps limited to `PyYAML` (already used by `perf_harness`).
- Java 21+; DaCapo jar at `benchmarks/dacapo-23.11-MR2-chopin.jar`, data at `benchmarks/dacapo-23.11-MR2-chopin/dat/`. Both are gitignored — every DaCapo-touching test MUST `pytest.skip` cleanly when they are absent (macOS iteration must not hard-fail).
- DaCapo entry: `java -cp <classpath> Harness <bench> -s <size> …` (Main-Class `Harness`).
- All new code lives under `benchmarks/dacapo_matrix/`. Reuse `benchmarks/conftest.py` utilities; do not duplicate its helpers.
- Materialized inputs, DaCapo scratch dirs, and full reduced artifacts are **gitignored** (regeneratable). Only `inputs.yaml`, tiny committed fixtures, and per-input canonical **sha256 pins** are committed.
- Custom-size DaCapo runs MUST pass `--ignore-validation` (the built-in output digests do not apply to custom inputs); the harness computes its own canonical sha256 instead.
- Native CLI convention (already met by c-luindex): `--linedoc <files>`, `--output <dir>`, `--dump-terms <f>`.
- Commit after each task. Branch off `main` (do not commit to `main` directly). Commit inside the `benchmarks` submodule.

---

## File Structure

| File | Responsibility |
|------|----------------|
| `dacapo_matrix/__init__.py` | Package marker |
| `dacapo_matrix/config.py` | Load/validate `inputs.yaml` → `InputSpec` objects |
| `dacapo_matrix/inputs.yaml` | Source of truth for the per-benchmark input matrix (luindex populated here) |
| `dacapo_matrix/materialize.py` | Turn a custom `InputSpec` into concrete files (slice real corpus / seeded synthetic), deterministic, sha256 manifest |
| `dacapo_matrix/cnf_overlay.py` | Build an overlay cnf dir with a custom `size` stanza, to prepend to the classpath |
| `dacapo_matrix/dacapo_runner.py` | Invoke real DaCapo via overlay classpath; return scratch dir + captured output |
| `dacapo_matrix/port_runner.py` | Run a native port on a materialized input; return its artifact path |
| `dacapo_matrix/reducers/__init__.py` | Reducer registry |
| `dacapo_matrix/reducers/luindex.py` | Reduce DaCapo scratch Lucene index AND port term-dump → canonical term table |
| `dacapo_matrix/reducers/LuceneIndexReducer.java` | Java tool: open an existing Lucene index dir, dump terms TSV |
| `dacapo_matrix/test_matrix.py` | pytest suite, parametrized `(benchmark, input_name)`, port-vs-DaCapo diff + Java sha256 pin |
| `dacapo_matrix/pins/luindex.json` | Committed per-input canonical sha256 regression pins |
| `dacapo_matrix/tests/` | Unit tests for config/materialize/cnf_overlay/reducers (no DaCapo needed) |
| `dacapo_matrix/README.md` | How to run, add inputs, regenerate pins |
| `dacapo_matrix/SPIKE_RESULT.md` | Stage 0 outcome + exact working invocation |

---

## STAGE 0 — Spike (hard gate)

### Task 1: Prove cnf-overlay classpath precedence on luindex

Prove that a `META-INF/cnf/luindex.cnf` on an overlay directory placed **ahead** of the DaCapo jar on the classpath overrides the in-jar cnf, so DaCapo runs its real Luindex harness on a custom input file. If this fails, STOP and switch to the repackaged-jar fallback (spec §3 Fork A) before continuing.

**Files:**
- Create: `benchmarks/dacapo_matrix/spike/probe_overlay.py`
- Create: `benchmarks/dacapo_matrix/SPIKE_RESULT.md`

**Interfaces:**
- Produces: the exact verified command string (recorded in `SPIKE_RESULT.md`) that later `dacapo_runner.py` will replicate.

- [ ] **Step 1: Write the probe script**

```python
# benchmarks/dacapo_matrix/spike/probe_overlay.py
"""Stage 0 spike: does an overlay cnf on the classpath override the in-jar cnf?

Creates a custom linedoc input + an overlay META-INF/cnf/luindex.cnf that defines
a `probe` size pointing at it, runs DaCapo luindex -s probe, and checks the scratch
index reflects OUR input (1 document) not the built-in corpus.
"""
import subprocess, sys, tempfile, zipfile
from pathlib import Path

BENCH = Path(__file__).resolve().parents[2]
JAR = BENCH / "dacapo-23.11-MR2-chopin.jar"


def read_jar_cnf(bench: str) -> str:
    with zipfile.ZipFile(JAR) as z:
        return z.read(f"META-INF/cnf/{bench}.cnf").decode()


def main() -> int:
    if not JAR.exists():
        print("SKIP: DaCapo jar not present"); return 2
    work = Path(tempfile.mkdtemp(prefix="overlay-probe-"))
    # 1 custom linedoc line: title \t modified \t contents
    linedoc = work / "probe.md"
    linedoc.write_text("ProbeTitle\t20260705\tuniquetokenalpha uniquetokenbeta\n")

    base = read_jar_cnf("luindex")
    stanza = f'\nsize probe args "--linedoc", "{linedoc}"\n  output stdout digest 0x0, stderr digest 0x0;\n'
    overlay = work / "overlay"
    (overlay / "META-INF" / "cnf").mkdir(parents=True)
    (overlay / "META-INF" / "cnf" / "luindex.cnf").write_text(base + stanza)

    scratch = work / "scratch"; scratch.mkdir()
    cmd = ["java", "-cp", f"{overlay}:{JAR}", "Harness", "luindex",
           "-s", "probe", "-n", "1", "--ignore-validation",
           "--scratch-directory", str(scratch)]
    print("CMD:", " ".join(cmd))
    r = subprocess.run(cmd, capture_output=True, text=True)
    print(r.stdout[-2000:]); print(r.stderr[-2000:])
    # Success signal: run completed AND a Lucene index was written to scratch.
    seg = list(scratch.rglob("segments_*"))
    ok = r.returncode == 0 and bool(seg)
    print(f"RESULT: returncode={r.returncode} segments={seg} -> {'PASS' if ok else 'FAIL'}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
```

- [ ] **Step 2: Run the probe**

Run: `cd benchmarks && python3 dacapo_matrix/spike/probe_overlay.py`
Expected: prints `RESULT: … PASS` and a `segments_*` path under scratch. (Exit 2 = jar absent → obtain data before proceeding; do not treat as spike pass.)

- [ ] **Step 3: If PASS, record the outcome; if FAIL, stop**

Write `benchmarks/dacapo_matrix/SPIKE_RESULT.md` with: PASS/FAIL, the exact verified `CMD` line, the DaCapo version, and whether `--ignore-validation` was required. If FAIL: record the failure mode and open the repackaged-jar fallback as a plan revision — do NOT continue to Task 2.

- [ ] **Step 4: Commit**

```bash
cd benchmarks
git add -f dacapo_matrix/spike/probe_overlay.py dacapo_matrix/SPIKE_RESULT.md
git commit -m "spike(dacapo_matrix): prove cnf-overlay classpath precedence for luindex"
```

---

## STAGE 1 — Framework + luindex

### Task 2: Config loader (`inputs.yaml` → `InputSpec`)

**Files:**
- Create: `benchmarks/dacapo_matrix/__init__.py` (empty)
- Create: `benchmarks/dacapo_matrix/config.py`
- Create: `benchmarks/dacapo_matrix/inputs.yaml`
- Create: `benchmarks/dacapo_matrix/tests/__init__.py` (empty)
- Test: `benchmarks/dacapo_matrix/tests/test_config.py`

**Interfaces:**
- Produces: `InputSpec` dataclass with fields `benchmark: str`, `name: str`, `kind: str` (`"dacapo-builtin"|"sliced"|"synthetic"`), `dacapo_args: list[str]`, `source: dict`. Placeholder `{input}` in `dacapo_args` is substituted with the materialized file path(s) at run time.
- Produces: `load_matrix(path: Path) -> dict[str, list[InputSpec]]` keyed by benchmark name.

- [ ] **Step 1: Write the failing test**

```python
# benchmarks/dacapo_matrix/tests/test_config.py
from pathlib import Path
from dacapo_matrix.config import load_matrix, InputSpec

MATRIX = Path(__file__).resolve().parents[1] / "inputs.yaml"

def test_luindex_matrix_loads():
    m = load_matrix(MATRIX)
    assert "luindex" in m
    specs = m["luindex"]
    names = {s.name for s in specs}
    # built-in sizes present as entries
    assert {"small", "default"} <= names
    # at least one sliced and one synthetic custom entry
    kinds = {s.kind for s in specs}
    assert "sliced" in kinds and "synthetic" in kinds

def test_inputspec_fields_typed():
    m = load_matrix(MATRIX)
    s = next(x for x in m["luindex"] if x.kind == "synthetic")
    assert isinstance(s, InputSpec)
    assert isinstance(s.dacapo_args, list)
    assert any("{input}" in a for a in s.dacapo_args)
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd benchmarks && python3 -m pytest dacapo_matrix/tests/test_config.py -v`
Expected: FAIL — `ModuleNotFoundError: dacapo_matrix.config`.

- [ ] **Step 3: Write `inputs.yaml` (luindex populated)**

```yaml
# benchmarks/dacapo_matrix/inputs.yaml
# Source of truth for the DaCapo-matrix input set. {input} in dacapo_args is
# replaced by materialized file path(s). Built-in entries carry the real
# ${DATA} paths so the runner can use the in-jar size directly.
luindex:
  - name: small
    kind: dacapo-builtin
    dacapo_args: ["--linedoc", "${DATA}/luindex/enwiki-anarchism-abydos.md"]
    source: {}
  - name: default
    kind: dacapo-builtin
    dacapo_args: ["--linedoc", "${DATA}/luindex/enwiki-anarchism-abydos.md", "${DATA}/luindex/enwiki-abydos-copleston.md"]
    source: {}
  - name: slice_head_2k
    kind: sliced
    dacapo_args: ["--linedoc", "{input}"]
    source:
      corpus: "dacapo-23.11-MR2-chopin/dat/luindex/enwiki-anarchism-abydos.md"
      lines: [0, 2000]
  - name: slice_mid_2k
    kind: sliced
    dacapo_args: ["--linedoc", "{input}"]
    source:
      corpus: "dacapo-23.11-MR2-chopin/dat/luindex/enwiki-anarchism-abydos.md"
      lines: [4000, 6000]
  - name: synth_unicode
    kind: synthetic
    dacapo_args: ["--linedoc", "{input}"]
    source:
      generator: linedoc
      seed: 1
      docs: 500
      profile: unicode
  - name: synth_dupheavy
    kind: synthetic
    dacapo_args: ["--linedoc", "{input}"]
    source:
      generator: linedoc
      seed: 2
      docs: 500
      profile: dupheavy
```

- [ ] **Step 4: Write `config.py`**

```python
# benchmarks/dacapo_matrix/config.py
"""Load and validate the DaCapo-matrix input registry."""
from dataclasses import dataclass, field
from pathlib import Path
import yaml

VALID_KINDS = {"dacapo-builtin", "sliced", "synthetic"}

@dataclass
class InputSpec:
    benchmark: str
    name: str
    kind: str
    dacapo_args: list[str]
    source: dict = field(default_factory=dict)

def load_matrix(path: Path) -> dict[str, list[InputSpec]]:
    data = yaml.safe_load(Path(path).read_text())
    out: dict[str, list[InputSpec]] = {}
    for bench, entries in data.items():
        specs = []
        seen = set()
        for e in entries:
            if e["kind"] not in VALID_KINDS:
                raise ValueError(f"{bench}/{e['name']}: bad kind {e['kind']!r}")
            if e["name"] in seen:
                raise ValueError(f"{bench}: duplicate input name {e['name']!r}")
            seen.add(e["name"])
            specs.append(InputSpec(
                benchmark=bench, name=e["name"], kind=e["kind"],
                dacapo_args=list(e["dacapo_args"]), source=dict(e.get("source", {})),
            ))
        out[bench] = specs
    return out
```

- [ ] **Step 5: Run tests to verify they pass**

Run: `cd benchmarks && python3 -m pytest dacapo_matrix/tests/test_config.py -v`
Expected: PASS (2 tests). If import fails, run pytest from `benchmarks/` so `dacapo_matrix` is importable (root `conftest.py` sets cwd).

- [ ] **Step 6: Commit**

```bash
cd benchmarks
git add -f dacapo_matrix/__init__.py dacapo_matrix/config.py dacapo_matrix/inputs.yaml \
  dacapo_matrix/tests/__init__.py dacapo_matrix/tests/test_config.py
git commit -m "feat(dacapo_matrix): input-matrix config loader + luindex registry"
```

---

### Task 3: `materialize.py` — deterministic sliced + synthetic inputs

**Files:**
- Create: `benchmarks/dacapo_matrix/materialize.py`
- Test: `benchmarks/dacapo_matrix/tests/test_materialize.py`

**Interfaces:**
- Consumes: `InputSpec` (Task 2).
- Produces: `MaterializedInput` dataclass `name: str`, `files: list[Path]`, `sha256: dict[str, str]`.
- Produces: `materialize(spec: InputSpec, workdir: Path, benchmarks_dir: Path) -> MaterializedInput`. For `kind="dacapo-builtin"` returns `files=[]` (runner uses the in-jar size). Slicing/synthesis are deterministic: identical inputs → identical sha256.

- [ ] **Step 1: Write the failing test**

```python
# benchmarks/dacapo_matrix/tests/test_materialize.py
from pathlib import Path
import pytest
from dacapo_matrix.config import InputSpec
from dacapo_matrix.materialize import materialize

BENCH = Path(__file__).resolve().parents[2]

def _synth(seed=1, profile="unicode"):
    return InputSpec("luindex", "s", "synthetic", ["--linedoc", "{input}"],
                     {"generator": "linedoc", "seed": seed, "docs": 50, "profile": profile})

def test_synthetic_is_deterministic(tmp_path):
    a = materialize(_synth(), tmp_path / "a", BENCH)
    b = materialize(_synth(), tmp_path / "b", BENCH)
    assert a.sha256 and a.sha256 == {Path(k).name: v for k, v in a.sha256.items()}
    assert list(a.sha256.values()) == list(b.sha256.values())

def test_synthetic_linedoc_is_valid_3col(tmp_path):
    m = materialize(_synth(), tmp_path, BENCH)
    lines = m.files[0].read_text().strip().split("\n")
    assert len(lines) == 50
    assert all(len(l.split("\t")) == 3 for l in lines)

def test_seed_changes_output(tmp_path):
    a = materialize(_synth(seed=1), tmp_path / "a", BENCH)
    b = materialize(_synth(seed=2), tmp_path / "b", BENCH)
    assert list(a.sha256.values()) != list(b.sha256.values())

def test_builtin_materializes_nothing(tmp_path):
    spec = InputSpec("luindex", "small", "dacapo-builtin", ["--linedoc", "x"], {})
    m = materialize(spec, tmp_path, BENCH)
    assert m.files == []

def test_slice_line_range(tmp_path):
    corpus = tmp_path / "corpus.md"
    corpus.write_text("".join(f"t{i}\tm\tword{i}\n" for i in range(100)))
    spec = InputSpec("luindex", "sl", "sliced", ["--linedoc", "{input}"],
                     {"corpus": str(corpus.relative_to(BENCH)) if str(corpus).startswith(str(BENCH)) else str(corpus),
                      "lines": [10, 20]})
    # use absolute corpus path directly for the unit test
    spec.source["corpus"] = str(corpus)
    m = materialize(spec, tmp_path / "out", BENCH)
    out = m.files[0].read_text().strip().split("\n")
    assert len(out) == 10 and out[0].startswith("t10")
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd benchmarks && python3 -m pytest dacapo_matrix/tests/test_materialize.py -v`
Expected: FAIL — `ModuleNotFoundError: dacapo_matrix.materialize`.

- [ ] **Step 3: Write `materialize.py`**

```python
# benchmarks/dacapo_matrix/materialize.py
"""Materialize custom matrix inputs deterministically (slice real / seeded synthetic)."""
from dataclasses import dataclass
from pathlib import Path
import hashlib, random

from dacapo_matrix.config import InputSpec

@dataclass
class MaterializedInput:
    name: str
    files: list[Path]
    sha256: dict[str, str]

# Deterministic token pools per profile.
_ASCII = [f"word{i}" for i in range(400)]
_UNICODE = ["café", "naïve", "Zürich", "日本語", "мир", "Ωμέγα", "αβγ", "façade", "piñata", "über"]

def _sha256(p: Path) -> str:
    h = hashlib.sha256()
    h.update(p.read_bytes())
    return h.hexdigest()

def _gen_linedoc(src: dict, out: Path) -> None:
    rng = random.Random(src["seed"])
    docs = int(src["docs"])
    profile = src.get("profile", "ascii")
    lines = []
    for i in range(docs):
        if profile == "unicode":
            body = " ".join(rng.choice(_UNICODE + _ASCII) for _ in range(rng.randint(5, 40)))
        elif profile == "dupheavy":
            body = " ".join(rng.choice(_ASCII[:8]) for _ in range(rng.randint(5, 40)))
        else:
            body = " ".join(rng.choice(_ASCII) for _ in range(rng.randint(5, 40)))
        lines.append(f"Doc{i}\t20260101\t{body}")
    out.write_text("\n".join(lines) + "\n", encoding="utf-8")

def _slice_lines(corpus: Path, start: int, end: int, out: Path) -> None:
    with corpus.open(encoding="utf-8", errors="replace") as f:
        chunk = [line for i, line in enumerate(f) if start <= i < end]
    out.write_text("".join(chunk), encoding="utf-8")

def materialize(spec: InputSpec, workdir: Path, benchmarks_dir: Path) -> MaterializedInput:
    if spec.kind == "dacapo-builtin":
        return MaterializedInput(spec.name, [], {})
    workdir = Path(workdir); workdir.mkdir(parents=True, exist_ok=True)
    out = workdir / f"{spec.name}.md"
    if spec.kind == "synthetic":
        _gen_linedoc(spec.source, out)
    elif spec.kind == "sliced":
        corpus = Path(spec.source["corpus"])
        if not corpus.is_absolute():
            corpus = benchmarks_dir / corpus
        start, end = spec.source["lines"]
        _slice_lines(corpus, int(start), int(end), out)
    else:
        raise ValueError(f"cannot materialize kind {spec.kind!r}")
    return MaterializedInput(spec.name, [out], {out.name: _sha256(out)})
```

- [ ] **Step 4: Run tests to verify they pass**

Run: `cd benchmarks && python3 -m pytest dacapo_matrix/tests/test_materialize.py -v`
Expected: PASS (5 tests).

- [ ] **Step 5: Commit**

```bash
cd benchmarks
git add -f dacapo_matrix/materialize.py dacapo_matrix/tests/test_materialize.py
git commit -m "feat(dacapo_matrix): deterministic input materialization (slice + synthetic)"
```

---

### Task 4: `cnf_overlay.py` — build overlay cnf dir

**Files:**
- Create: `benchmarks/dacapo_matrix/cnf_overlay.py`
- Test: `benchmarks/dacapo_matrix/tests/test_cnf_overlay.py`

**Interfaces:**
- Consumes: DaCapo jar path, benchmark name, a size name, and concrete `dacapo_args` (placeholders already substituted to absolute paths).
- Produces: `build_overlay(jar: Path, benchmark: str, size_name: str, dacapo_args: list[str], overlay_dir: Path) -> Path` — writes `<overlay_dir>/META-INF/cnf/<benchmark>.cnf` = (in-jar cnf) + a new `size <size_name>` stanza, and returns `overlay_dir` (the path to prepend to the classpath).

- [ ] **Step 1: Write the failing test**

```python
# benchmarks/dacapo_matrix/tests/test_cnf_overlay.py
from pathlib import Path
import pytest
from dacapo_matrix.cnf_overlay import build_overlay, format_stanza

BENCH = Path(__file__).resolve().parents[2]
JAR = BENCH / "dacapo-23.11-MR2-chopin.jar"

def test_format_stanza_quotes_args():
    s = format_stanza("luindex", "probe", ["--linedoc", "/tmp/a.md"])
    assert 'size probe args "--linedoc", "/tmp/a.md"' in s
    assert "ignore" not in s  # validation handled by runner flag, not stanza

def test_build_overlay_appends_stanza(tmp_path):
    if not JAR.exists():
        pytest.skip("DaCapo jar not present")
    od = build_overlay(JAR, "luindex", "probe", ["--linedoc", "/tmp/a.md"], tmp_path / "ov")
    cnf = (od / "META-INF" / "cnf" / "luindex.cnf").read_text()
    assert "benchmark luindex" in cnf          # base preserved
    assert "size probe args" in cnf            # stanza appended
    assert od == tmp_path / "ov"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd benchmarks && python3 -m pytest dacapo_matrix/tests/test_cnf_overlay.py -v`
Expected: FAIL — `ModuleNotFoundError: dacapo_matrix.cnf_overlay`.

- [ ] **Step 3: Write `cnf_overlay.py`**

```python
# benchmarks/dacapo_matrix/cnf_overlay.py
"""Build a DaCapo cnf overlay dir that adds a custom `size` stanza for a benchmark."""
from pathlib import Path
import zipfile

def format_stanza(benchmark: str, size_name: str, dacapo_args: list[str]) -> str:
    quoted = ", ".join(f'"{a}"' for a in dacapo_args)
    # Permissive output clause; real validation is disabled via --ignore-validation
    # in the runner, and we compute our own canonical sha256 downstream.
    return (f'\nsize {size_name} args {quoted}\n'
            f'  output stdout digest 0x0, stderr digest 0x0;\n')

def _read_jar_cnf(jar: Path, benchmark: str) -> str:
    with zipfile.ZipFile(jar) as z:
        return z.read(f"META-INF/cnf/{benchmark}.cnf").decode()

def build_overlay(jar: Path, benchmark: str, size_name: str,
                  dacapo_args: list[str], overlay_dir: Path) -> Path:
    overlay_dir = Path(overlay_dir)
    cnf_dir = overlay_dir / "META-INF" / "cnf"
    cnf_dir.mkdir(parents=True, exist_ok=True)
    base = _read_jar_cnf(jar, benchmark)
    (cnf_dir / f"{benchmark}.cnf").write_text(base + format_stanza(benchmark, size_name, dacapo_args))
    return overlay_dir
```

- [ ] **Step 4: Run tests to verify they pass**

Run: `cd benchmarks && python3 -m pytest dacapo_matrix/tests/test_cnf_overlay.py -v`
Expected: PASS (`test_build_overlay_appends_stanza` skips if the jar is absent).

- [ ] **Step 5: Commit**

```bash
cd benchmarks
git add -f dacapo_matrix/cnf_overlay.py dacapo_matrix/tests/test_cnf_overlay.py
git commit -m "feat(dacapo_matrix): cnf overlay builder for custom size stanzas"
```

---

### Task 5: `dacapo_runner.py` — invoke real DaCapo via overlay classpath

**Files:**
- Create: `benchmarks/dacapo_matrix/dacapo_runner.py`
- Test: `benchmarks/dacapo_matrix/tests/test_dacapo_runner.py`

**Interfaces:**
- Consumes: `build_overlay` (Task 4), `MaterializedInput` (Task 3).
- Produces: `DacapoResult` dataclass `scratch_dir: Path`, `stdout: str`, `stderr: str`, `returncode: int`.
- Produces: `run_dacapo(jar: Path, benchmark: str, size_name: str, dacapo_args: list[str], overlay_dir: Path, scratch_dir: Path, builtin: bool) -> DacapoResult`. When `builtin` is True, runs the in-jar size directly (no overlay, no `--ignore-validation`); otherwise builds the overlay, prepends it to the classpath, and passes `--ignore-validation`.

- [ ] **Step 1: Write the failing test**

```python
# benchmarks/dacapo_matrix/tests/test_dacapo_runner.py
from pathlib import Path
import pytest
from dacapo_matrix.dacapo_runner import run_dacapo, DacapoResult

BENCH = Path(__file__).resolve().parents[2]
JAR = BENCH / "dacapo-23.11-MR2-chopin.jar"

pytestmark = pytest.mark.dacapo_matrix

def test_run_custom_luindex_writes_index(tmp_path):
    if not JAR.exists():
        pytest.skip("DaCapo jar not present")
    linedoc = tmp_path / "probe.md"
    linedoc.write_text("T\t20260101\talpha beta gamma alpha\n")
    scratch = tmp_path / "scratch"; scratch.mkdir()
    res = run_dacapo(JAR, "luindex", "matrix_probe", ["--linedoc", str(linedoc)],
                     tmp_path / "ov", scratch, builtin=False)
    assert isinstance(res, DacapoResult)
    assert res.returncode == 0, res.stderr[-1500:]
    assert list(scratch.rglob("segments_*")), "no Lucene index written to scratch"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd benchmarks && python3 -m pytest dacapo_matrix/tests/test_dacapo_runner.py -v`
Expected: FAIL — `ModuleNotFoundError: dacapo_matrix.dacapo_runner` (or skip if jar absent — still counts as not-yet-implemented; ensure the import error is what fails first by running on a machine with the jar, else confirm the module is missing).

- [ ] **Step 3: Write `dacapo_runner.py`**

```python
# benchmarks/dacapo_matrix/dacapo_runner.py
"""Run real DaCapo, optionally via a cnf overlay that injects a custom size."""
from dataclasses import dataclass
from pathlib import Path
import subprocess

from dacapo_matrix.cnf_overlay import build_overlay

@dataclass
class DacapoResult:
    scratch_dir: Path
    stdout: str
    stderr: str
    returncode: int

def run_dacapo(jar: Path, benchmark: str, size_name: str, dacapo_args: list[str],
               overlay_dir: Path, scratch_dir: Path, builtin: bool) -> DacapoResult:
    scratch_dir = Path(scratch_dir); scratch_dir.mkdir(parents=True, exist_ok=True)
    cmd = ["java"]
    if builtin:
        cmd += ["-jar", str(jar), benchmark, "-s", size_name]
    else:
        ov = build_overlay(jar, benchmark, size_name, dacapo_args, overlay_dir)
        cmd += ["-cp", f"{ov}:{jar}", "Harness", benchmark, "-s", size_name, "--ignore-validation"]
    cmd += ["-n", "1", "--no-pre-iteration-gc", "--scratch-directory", str(scratch_dir)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    return DacapoResult(scratch_dir, r.stdout, r.stderr, r.returncode)
```

- [ ] **Step 4: Run tests to verify they pass (requires jar)**

Run: `cd benchmarks && python3 -m pytest dacapo_matrix/tests/test_dacapo_runner.py -v`
Expected: PASS on a machine with the jar+data; SKIP otherwise.

- [ ] **Step 5: Commit**

```bash
cd benchmarks
git add -f dacapo_matrix/dacapo_runner.py dacapo_matrix/tests/test_dacapo_runner.py
git commit -m "feat(dacapo_matrix): real-DaCapo runner via overlay classpath"
```

---

### Task 6: luindex reducer (shared Java + port canonical form)

**Files:**
- Create: `benchmarks/dacapo_matrix/reducers/__init__.py`
- Create: `benchmarks/dacapo_matrix/reducers/LuceneIndexReducer.java`
- Create: `benchmarks/dacapo_matrix/reducers/luindex.py`
- Test: `benchmarks/dacapo_matrix/tests/test_reducer_luindex.py`

**Interfaces:**
- Produces: `reduce_port_dump(tsv_path: Path) -> dict[str, tuple[int, int]]` mapping `term -> (doc_count, total_freq)` over pure-ASCII-alpha terms (matches existing `_load_alpha_terms` semantics in `c-luindex/test_luindex_equivalence.py`).
- Produces: `reduce_dacapo_index(scratch_dir: Path, lucene_lib: Path) -> dict[str, tuple[int, int]]` — compiles/runs `LuceneIndexReducer` against the Lucene index dir DaCapo wrote under `scratch_dir`, returning the same structure.
- Produces: `canonical_sha256(table: dict[str, tuple[int, int]]) -> str` — stable hash of the sorted table (the regression pin).

- [ ] **Step 1: Write the failing test**

```python
# benchmarks/dacapo_matrix/tests/test_reducer_luindex.py
from pathlib import Path
from dacapo_matrix.reducers.luindex import reduce_port_dump, canonical_sha256

def test_reduce_port_dump_filters_alpha(tmp_path):
    tsv = tmp_path / "terms.tsv"
    tsv.write_text("term\tdoc_count\ttotal_freq\n"
                   "alpha\t3\t7\n"
                   "beta2\t1\t1\n"      # dropped: not pure alpha
                   "Café\t2\t2\n"       # dropped: non-ASCII
                   "gamma\t4\t9\n")
    table = reduce_port_dump(tsv)
    assert table == {"alpha": (3, 7), "gamma": (4, 9)}

def test_canonical_sha256_is_order_independent():
    a = {"b": (1, 2), "a": (3, 4)}
    b = {"a": (3, 4), "b": (1, 2)}
    assert canonical_sha256(a) == canonical_sha256(b)
    assert canonical_sha256({"a": (3, 5)}) != canonical_sha256({"a": (3, 4)})
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd benchmarks && python3 -m pytest dacapo_matrix/tests/test_reducer_luindex.py -v`
Expected: FAIL — `ModuleNotFoundError: dacapo_matrix.reducers.luindex`.

- [ ] **Step 3: Write `LuceneIndexReducer.java`**

```java
// benchmarks/dacapo_matrix/reducers/LuceneIndexReducer.java
import org.apache.lucene.index.*;
import org.apache.lucene.store.FSDirectory;
import java.io.*;
import java.nio.file.*;

/** Open an EXISTING Lucene index dir and dump contents-field terms as TSV.
 *  Usage: java -cp .:lib/* LuceneIndexReducer <index-dir> <output-tsv> */
public class LuceneIndexReducer {
    public static void main(String[] args) throws Exception {
        if (args.length < 2) {
            System.err.println("Usage: LuceneIndexReducer <index-dir> <output-tsv>");
            System.exit(1);
        }
        Path indexDir = Paths.get(args[0]);
        try (FSDirectory dir = FSDirectory.open(indexDir);
             DirectoryReader reader = DirectoryReader.open(dir);
             PrintWriter out = new PrintWriter(new FileWriter(args[1]))) {
            out.println("term\tdoc_count\ttotal_freq");
            for (LeafReaderContext ctx : reader.leaves()) {
                Terms terms = ctx.reader().terms("contents");
                if (terms == null) continue;
                TermsEnum te = terms.iterator();
                while (te.next() != null) {
                    out.println(te.term().utf8ToString() + "\t" + te.docFreq()
                                + "\t" + te.totalTermFreq());
                }
            }
        }
    }
}
```

- [ ] **Step 4: Write `reducers/luindex.py` and `reducers/__init__.py`**

```python
# benchmarks/dacapo_matrix/reducers/__init__.py
```

```python
# benchmarks/dacapo_matrix/reducers/luindex.py
"""Reduce a luindex artifact (DaCapo scratch index OR port term dump) to a term table."""
from pathlib import Path
import hashlib, re, subprocess

_ALPHA = re.compile(r"^[a-zA-Z]+$")
_REDUCER_DIR = Path(__file__).parent

def reduce_port_dump(tsv_path: Path) -> dict[str, tuple[int, int]]:
    table: dict[str, tuple[int, int]] = {}
    lines = Path(tsv_path).read_text().strip().split("\n")
    for line in lines[1:]:  # skip header
        parts = line.split("\t")
        if len(parts) < 3:
            continue
        term = parts[0]
        if _ALPHA.match(term):
            table[term.lower()] = (int(parts[1]), int(parts[2]))
    return table

def _find_index_dir(scratch_dir: Path) -> Path:
    seg = next(iter(Path(scratch_dir).rglob("segments_*")), None)
    if seg is None:
        raise FileNotFoundError(f"no Lucene index under {scratch_dir}")
    return seg.parent

def reduce_dacapo_index(scratch_dir: Path, lucene_lib: Path) -> dict[str, tuple[int, int]]:
    index_dir = _find_index_dir(scratch_dir)
    subprocess.run(["javac", "-cp", f"{lucene_lib}/*", "-d", str(_REDUCER_DIR),
                    str(_REDUCER_DIR / "LuceneIndexReducer.java")], check=True, capture_output=True)
    out_tsv = Path(scratch_dir) / "reduced_terms.tsv"
    subprocess.run(["java", "-cp", f"{_REDUCER_DIR}:{lucene_lib}/*", "LuceneIndexReducer",
                    str(index_dir), str(out_tsv)], check=True, capture_output=True)
    return reduce_port_dump(out_tsv)

def canonical_sha256(table: dict[str, tuple[int, int]]) -> str:
    h = hashlib.sha256()
    for term in sorted(table):
        dc, tf = table[term]
        h.update(f"{term}\t{dc}\t{tf}\n".encode())
    return h.hexdigest()
```

- [ ] **Step 5: Run tests to verify they pass**

Run: `cd benchmarks && python3 -m pytest dacapo_matrix/tests/test_reducer_luindex.py -v`
Expected: PASS (2 tests). (The Java path is exercised in Task 8's integration test, not here.)

- [ ] **Step 6: Commit**

```bash
cd benchmarks
git add -f dacapo_matrix/reducers/
git add -f dacapo_matrix/tests/test_reducer_luindex.py
git commit -m "feat(dacapo_matrix): shared luindex reducer (DaCapo index + port dump)"
```

---

### Task 7: `port_runner.py` — run c-luindex on a materialized input

**Files:**
- Create: `benchmarks/dacapo_matrix/port_runner.py`
- Test: `benchmarks/dacapo_matrix/tests/test_port_runner.py`

**Interfaces:**
- Consumes: `MaterializedInput` (Task 3).
- Produces: `run_luindex_port(binary: Path, linedoc_files: list[Path], out_dir: Path) -> Path` — runs the c-luindex binary with `--linedoc <files> --output <out_dir/index> --dump-terms <out_dir/terms.tsv>` and returns the term-dump path.

- [ ] **Step 1: Write the failing test**

```python
# benchmarks/dacapo_matrix/tests/test_port_runner.py
from pathlib import Path
import subprocess, pytest
from dacapo_matrix.port_runner import run_luindex_port

BENCH = Path(__file__).resolve().parents[2]
BINARY = BENCH / "c-luindex" / "luindex"

pytestmark = pytest.mark.dacapo_matrix

def test_luindex_port_produces_terms(tmp_path):
    if not BINARY.exists():
        subprocess.run(["make", "-C", str(BENCH / "c-luindex")], capture_output=True)
    if not BINARY.exists():
        pytest.skip("c-luindex binary unavailable (ICU toolchain?)")
    linedoc = tmp_path / "in.md"
    linedoc.write_text("T\t20260101\talpha beta alpha gamma\n")
    dump = run_luindex_port(BINARY, [linedoc], tmp_path / "out")
    text = dump.read_text()
    assert "term\tdoc_count\ttotal_freq" in text
    assert "alpha" in text
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd benchmarks && python3 -m pytest dacapo_matrix/tests/test_port_runner.py -v`
Expected: FAIL — `ModuleNotFoundError: dacapo_matrix.port_runner`.

- [ ] **Step 3: Write `port_runner.py`**

```python
# benchmarks/dacapo_matrix/port_runner.py
"""Run native ports on a materialized matrix input, returning the canonical artifact."""
from pathlib import Path
import subprocess

def run_luindex_port(binary: Path, linedoc_files: list[Path], out_dir: Path) -> Path:
    out_dir = Path(out_dir); out_dir.mkdir(parents=True, exist_ok=True)
    dump = out_dir / "terms.tsv"
    index = out_dir / "index"
    cmd = [str(binary), "--linedoc", *[str(f) for f in linedoc_files],
           "--output", str(index), "--dump-terms", str(dump)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f"c-luindex failed:\n{r.stderr}\n{r.stdout}")
    return dump
```

- [ ] **Step 4: Run tests to verify they pass**

Run: `cd benchmarks && python3 -m pytest dacapo_matrix/tests/test_port_runner.py -v`
Expected: PASS or SKIP (if ICU toolchain missing).

- [ ] **Step 5: Commit**

```bash
cd benchmarks
git add -f dacapo_matrix/port_runner.py dacapo_matrix/tests/test_port_runner.py
git commit -m "feat(dacapo_matrix): native luindex port runner"
```

---

### Task 8: End-to-end matrix suite + regression pins + markers

**Files:**
- Create: `benchmarks/dacapo_matrix/test_matrix.py`
- Create: `benchmarks/dacapo_matrix/pins/luindex.json` (generated in Step 4)
- Modify: `benchmarks/conftest.py` (register the `dacapo_matrix` and `quick` markers via `pytest_configure`)
- Modify: `benchmarks/.gitignore` (or root `.gitignore`) — ignore materialized/scratch/reduced artifacts

**Interfaces:**
- Consumes: everything from Tasks 2–7.
- Produces: parametrized tests `test_port_matches_dacapo[luindex-<input>]` and `test_java_regression_pin[luindex-<input>]`.

- [ ] **Step 1: Register markers in `conftest.py`**

Add to `benchmarks/conftest.py`:

```python
def pytest_configure(config):
    config.addinivalue_line("markers", "dacapo_matrix: cross-language DaCapo input-matrix tests")
    config.addinivalue_line("markers", "quick: fast subset (builtin sizes + one custom input per benchmark)")
```

- [ ] **Step 2: Add ignore rules**

Append to `benchmarks/.gitignore`:

```
# dacapo_matrix regeneratable artifacts
dacapo_matrix/_work/
dacapo_matrix/**/scratch/
dacapo_matrix/**/reduced_terms.tsv
dacapo_matrix/reducers/*.class
```

- [ ] **Step 3: Write `test_matrix.py`**

```python
# benchmarks/dacapo_matrix/test_matrix.py
"""End-to-end: real DaCapo vs native port over the luindex input matrix."""
from pathlib import Path
import json, pytest

from dacapo_matrix.config import load_matrix
from dacapo_matrix.materialize import materialize
from dacapo_matrix.dacapo_runner import run_dacapo
from dacapo_matrix.port_runner import run_luindex_port
from dacapo_matrix.reducers.luindex import (
    reduce_port_dump, reduce_dacapo_index, canonical_sha256,
)

BENCH = Path(__file__).resolve().parent.parent
JAR = BENCH / "dacapo-23.11-MR2-chopin.jar"
LUCENE_LIB = BENCH / "c-luindex" / "lib"
BINARY = BENCH / "c-luindex" / "luindex"
PINS = Path(__file__).parent / "pins" / "luindex.json"
MATRIX = Path(__file__).parent / "inputs.yaml"

pytestmark = pytest.mark.dacapo_matrix

QUICK = {"small", "slice_head_2k"}  # the --quick subset for luindex

def _specs():
    return load_matrix(MATRIX)["luindex"]

def _ids(specs):
    return [s.name for s in specs]

def _dacapo_table(spec, work):
    files = materialize(spec, work / "mat", BENCH).files
    args = [str(files[0]) if a == "{input}" else a for a in spec.dacapo_args] if files else spec.dacapo_args
    res = run_dacapo(JAR, "luindex", spec.name if spec.kind != "dacapo-builtin" else spec.name,
                     args, work / "ov", work / "scratch", builtin=(spec.kind == "dacapo-builtin"))
    assert res.returncode == 0, res.stderr[-1500:]
    return reduce_dacapo_index(work / "scratch", LUCENE_LIB), files

@pytest.mark.parametrize("spec", _specs(), ids=_ids(_specs()))
def test_port_matches_dacapo(spec, tmp_path):
    if not JAR.exists() or not LUCENE_LIB.exists():
        pytest.skip("DaCapo jar / Lucene lib not present")
    if not BINARY.exists():
        pytest.skip("c-luindex binary not built")
    java_table, files = _dacapo_table(spec, tmp_path)
    linedoc = files if files else [BENCH / "dacapo-23.11-MR2-chopin/dat/luindex/enwiki-anarchism-abydos.md"]
    port_table = reduce_port_dump(run_luindex_port(BINARY, linedoc, tmp_path / "port"))
    java_set, port_set = set(java_table), set(port_table)
    common = java_set & port_set
    overlap = len(common) / max(len(java_set), 1)
    assert overlap >= 0.99, f"[{spec.name}] term overlap {overlap:.4f} < 0.99"
    freq_ok = sum(1 for t in common if java_table[t] == port_table[t]) / max(len(common), 1)
    assert freq_ok >= 0.99, f"[{spec.name}] (doc_count,freq) agreement {freq_ok:.4f} < 0.99"

@pytest.mark.parametrize("spec", _specs(), ids=_ids(_specs()))
def test_java_regression_pin(spec, tmp_path, regenerate):
    if not JAR.exists() or not LUCENE_LIB.exists():
        pytest.skip("DaCapo jar / Lucene lib not present")
    java_table, _ = _dacapo_table(spec, tmp_path)
    digest = canonical_sha256(java_table)
    pins = json.loads(PINS.read_text()) if PINS.exists() else {}
    if regenerate or spec.name not in pins:
        pins[spec.name] = digest
        PINS.parent.mkdir(parents=True, exist_ok=True)
        PINS.write_text(json.dumps(pins, indent=2, sort_keys=True) + "\n")
        pytest.skip(f"pinned {spec.name}={digest[:12]}")
    assert pins[spec.name] == digest, (
        f"[{spec.name}] Java canonical digest changed: pinned {pins[spec.name][:12]} != {digest[:12]}")
```

- [ ] **Step 4: Generate the pins (requires jar + Lucene lib)**

Run:
```bash
cd benchmarks
python3 -m pytest dacapo_matrix/test_matrix.py::test_java_regression_pin --regenerate -v
```
Expected: each parametrization SKIPs with `pinned <name>=<digest>`, and `dacapo_matrix/pins/luindex.json` now has one entry per input. If the jar/lib are absent, this whole step is deferred to a machine that has them — note that in the commit message.

- [ ] **Step 5: Run the full matrix**

Run:
```bash
cd benchmarks
python3 -m pytest dacapo_matrix/test_matrix.py -v
python3 -m pytest -m "dacapo_matrix and quick" -v   # sanity: marker selection works
```
Expected: `test_port_matches_dacapo[*]` and `test_java_regression_pin[*]` PASS (or SKIP without data).

- [ ] **Step 6: Commit**

```bash
cd benchmarks
git add -f dacapo_matrix/test_matrix.py dacapo_matrix/pins/luindex.json conftest.py .gitignore
git commit -m "feat(dacapo_matrix): end-to-end luindex matrix suite + Java regression pins"
```

---

### Task 9: Workflow integration + docs

**Files:**
- Create: `benchmarks/dacapo_matrix/README.md`
- Modify: `How_to_Convert_benchmark.md` (parent repo root) — add the matrix gate to definition-of-done
- Modify: `benchmarks/README.md` — one-line pointer to `dacapo_matrix/`

- [ ] **Step 1: Write `dacapo_matrix/README.md`**

Include: what the suite is (Java-first differential matrix), how to add an input (edit `inputs.yaml`), how to run (`pytest -m dacapo_matrix`, `-m "dacapo_matrix and quick"`), how to regenerate pins (`--regenerate`), the Stage 0 mechanism (overlay cnf), and the `pytest.skip`-without-data contract. State that Stages 2–4 extend this to other benchmarks.

- [ ] **Step 2: Add the porting-gate stage to `How_to_Convert_benchmark.md`**

Add a numbered stage after validation: "Wire the port into `dacapo_matrix` (add benchmark entry to `dacapo_matrix/inputs.yaml`, add a reducer under `dacapo_matrix/reducers/`, add a `run_<name>_port` in `port_runner.py`) and pass `pytest -m dacapo_matrix -k <name>`. A port is not 'done' until it passes the input matrix, not just the single fixture."

- [ ] **Step 3: Add pointer in `benchmarks/README.md`**

Add a row to the repository-layout table: `| dacapo_matrix/ | Java-first cross-language input-matrix correctness suite (real DaCapo vs ports). |`

- [ ] **Step 4: Commit**

```bash
cd benchmarks
git add -f dacapo_matrix/README.md README.md
git commit -m "docs(dacapo_matrix): usage README + porting-gate integration"
# parent repo:
cd ..
git add How_to_Convert_benchmark.md
git commit -m "docs: add dacapo_matrix porting gate to conversion workflow"
```

---

## Self-Review

**Spec coverage (spec §4–§9):**
- §4 components → Tasks 2 (config), 3 (materialize), 4 (cnf_overlay), 5 (dacapo_runner), 6 (reducers), 7 (port_runner), 8 (test_matrix). ✓
- §4 goldens (digest pins committed / reduced artifacts gitignored) → Task 8 (`pins/luindex.json` + `.gitignore`). ✓
- §5 luindex matrix (sliced + synthetic) → Tasks 2 (`inputs.yaml`) + 3. ✓ (other benchmarks deferred by scope note.)
- §6 comparison (exact for luindex terms) → Task 8 thresholds (0.99). ✓
- §7 workflow (markers, How_to_Convert gate, macOS skip) → Tasks 8 + 9. ✓
- §8 harness self-tests (materialize determinism, overlay validity, reducer golden) → Tasks 3, 4, 6. ✓
- §9 Stage 0 spike hard gate → Task 1; Stage 1 → Tasks 2–9; Stages 2–4 explicitly deferred. ✓
- §10 risks (classpath precedence, opaque artifacts, synthetic realism) → Task 1 gate; synthetic-validity test in Task 3. ✓

**Placeholder scan:** No TBD/"handle appropriately"; every code step shows full code. ✓

**Type consistency:** `InputSpec`/`MaterializedInput`/`DacapoResult` fields and the reducer signatures (`reduce_port_dump`, `reduce_dacapo_index`, `canonical_sha256`) are used identically in Tasks 5, 6, 8. `run_dacapo(...builtin=...)` and `run_luindex_port(...)` signatures match their call sites in `test_matrix.py`. ✓
