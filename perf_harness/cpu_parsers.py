"""Parsers and data models for Java CPU (execution-sample) profiles.

Companion to alloc_parsers.py. Where the allocation parsers attribute *bytes*
to the allocating class, these attribute *self-time samples* to the leaf frame's
class, so a run can be split into "main program" (the DaCapo driver) versus
"external library" (Lucene, zxing, ...) versus JDK runtime.

Input is the text emitted by:
    jfr print --events jdk.ExecutionSample <file>

Each event carries a stackTrace whose first frame is the currently-executing
(leaf) method; that leaf is what a self-sample is charged to.
"""
from __future__ import annotations

import re
from dataclasses import dataclass, field


# A stack frame line, e.g. "    org.apache.lucene.index.IndexWriter.addDocument(Document) line: 1234".
# Group 1 is the fully-qualified "pkg.Class.method" token up to the '(' of the
# (erased) signature. The date on the startTime line ("... (2026-07-05)") does
# not match because its '(' is preceded by whitespace.
_FRAME_RE = re.compile(r"^\s+([^\s(]+)\(")
_STACK_START_RE = re.compile(r"stackTrace\s*=\s*\[")


def _leaf_class(frame_token: str) -> str:
    """Reduce a 'pkg.Class.method' frame token to its 'pkg.Class' name."""
    return frame_token.rsplit(".", 1)[0]


@dataclass
class ExecutionSampleResult:
    total_samples: int
    samples_by_class: dict = field(default_factory=dict)

    def top_classes(self, n: int = 10) -> list:
        ranked = sorted(
            self.samples_by_class.items(), key=lambda kv: kv[1], reverse=True
        )
        return [{"class": cls, "samples": s} for cls, s in ranked[:n]]

    def bucket(self, classifier: "PackageClassifier") -> dict:
        """Fold per-class self-samples into the classifier's buckets."""
        counts: dict = {}
        for cls, samples in self.samples_by_class.items():
            b = classifier.classify(cls)
            counts[b] = counts.get(b, 0) + samples
        return counts


def aggregate_execution_samples(lines) -> ExecutionSampleResult:
    """Stream `jfr print --events jdk.ExecutionSample` text.

    Charges one self-sample to the leaf frame's class per event. Memory is
    O(unique-classes), not O(events), so it scales to real captures with
    hundreds of thousands of samples. Truncation markers ('...') and non-frame
    lines are skipped; only the first frame after each 'stackTrace = [' counts.
    """
    total_samples = 0
    samples_by_class: dict = {}
    awaiting_leaf = False
    for line in lines:
        if _STACK_START_RE.search(line):
            awaiting_leaf = True
            continue
        if not awaiting_leaf:
            continue
        m = _FRAME_RE.match(line)
        if m is None:
            continue
        cls = _leaf_class(m.group(1))
        total_samples += 1
        samples_by_class[cls] = samples_by_class.get(cls, 0) + 1
        awaiting_leaf = False
    return ExecutionSampleResult(
        total_samples=total_samples, samples_by_class=samples_by_class
    )


@dataclass
class PackageClassifier:
    """Maps a fully-qualified class name to a bucket by longest-listed prefix.

    Rules are evaluated in order; the first matching prefix wins, so list more
    specific prefixes before broader ones. Unmatched classes fall to
    default_bucket.
    """
    rules: list  # list[tuple[str prefix, str bucket]]
    default_bucket: str = "other"

    def classify(self, class_name: str) -> str:
        for prefix, bucket in self.rules:
            if class_name.startswith(prefix):
                return bucket
        return self.default_bucket


# Known third-party workload libraries per benchmark. This table is now only
# documentation / a QA aid — the classifier treats *any* non-driver, non-harness,
# non-JDK package as "library" by default (see build_classifier), so it covers
# all 22 DaCapo benchmarks uniformly without needing an exhaustive prefix list.
# Kept so the paper can name each benchmark's principal library.
LIBRARY_PREFIXES: dict = {
    "luindex": ["org.apache.lucene."],
    "lusearch": ["org.apache.lucene."],
    "sunflow": ["org.sunflow."],
    "xalan": ["org.apache.xalan.", "org.apache.xerces."],
    "h2": ["org.h2.", "org.apache.derbyTesting."],
    "graphchi": ["edu.cmu.graphchi.", "org.apache.commons.math."],
    "biojava": ["org.biojava."],
    "zxing": ["com.google.zxing."],
    "avrora": ["avrora.", "cck."],
    "batik": ["org.apache.batik.", "org.apache.xmlgraphics."],
    "eclipse": ["org.eclipse."],
    "fop": ["org.apache.fop.", "org.apache.batik.", "org.apache.xmlgraphics."],
    "jme": ["com.jme3."],
    "jython": ["org.python.", "org.antlr.", "org.objectweb.asm."],
    "kafka": ["org.apache.kafka.", "kafka.", "scala."],
    "pmd": ["net.sourceforge.pmd."],
    "spring": ["org.springframework.", "org.h2."],
    "tomcat": ["org.apache.tomcat.", "org.apache.catalina.", "org.eclipse.jdt."],
    "cassandra": ["org.apache.cassandra."],
    "h2o": ["water.", "hex."],
    "tradebeans": ["org.apache.geronimo.", "org.apache.derby.", "org.wildfly."],
    "tradesoap": ["org.apache.geronimo.", "org.apache.derby.", "org.wildfly."],
}

# JDK / platform packages — neither driver nor benchmark library.
_JDK_PREFIXES = ("java.", "jdk.", "sun.", "com.sun.", "javax.")


def build_classifier(dacapo_name: str) -> PackageClassifier:
    """Assemble the main/library/jdk classifier for a DaCapo benchmark.

    Buckets a leaf-frame class as:
      - harness: org.dacapo.harness.* (measurement scaffolding: timing, input
        MD5, setup) — split out so it can't masquerade as workload;
      - main:    org.dacapo.<name>.* (the benchmark's own driver);
      - jdk:     platform classes;
      - library: everything else (the external framework/library being driven).

    "library" is the default bucket, so the split is correct for any benchmark
    without an exhaustive per-benchmark prefix list. org.dacapo.harness. is
    listed before the broader org.dacapo. rule so first-match wins.
    """
    rules: list = [
        ("org.dacapo.harness.", "harness"),
        ("org.dacapo.", "main"),
    ]
    for prefix in _JDK_PREFIXES:
        rules.append((prefix, "jdk"))
    return PackageClassifier(rules=rules, default_bucket="library")


def bucket_percentages(counts: dict) -> dict:
    """Convert a bucket->sample-count map to bucket->percentage-of-total."""
    total = sum(counts.values())
    if total == 0:
        return {b: 0.0 for b in counts}
    return {b: 100.0 * c / total for b, c in counts.items()}


def workload_percentages(counts: dict, exclude=("harness",)) -> dict:
    """Percentages over the workload only, dropping scaffolding buckets.

    Harness setup (input hashing, timing) is one-time measurement overhead, not
    part of the benchmark workload; excluding it gives the paper-relevant
    main-vs-library split.
    """
    kept = {b: c for b, c in counts.items() if b not in exclude}
    return bucket_percentages(kept)
