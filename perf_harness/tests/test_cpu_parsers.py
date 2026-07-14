from __future__ import annotations

from perf_harness.cpu_parsers import (
    PackageClassifier,
    aggregate_execution_samples,
    bucket_percentages,
    build_classifier,
    workload_percentages,
)


# A representative `jfr print --events jdk.ExecutionSample` fragment. The first
# frame inside each stackTrace block is the leaf (currently-executing) method,
# which is what we attribute a self-sample to.
SAMPLE_TEXT = """\
jdk.ExecutionSample {
  startTime = 16:10:42.193 (2026-07-05)
  sampledThread = "main" (javaThreadId = 3)
  state = "STATE_RUNNABLE"
  stackTrace = [
    org.apache.lucene.index.IndexWriter.addDocument(Document) line: 1234
    org.dacapo.lusearch.Search.run() line: 56
  ]
}

jdk.ExecutionSample {
  startTime = 16:10:42.204 (2026-07-05)
  sampledThread = "main" (javaThreadId = 3)
  state = "STATE_RUNNABLE"
  stackTrace = [
    org.apache.lucene.store.FSDirectory.listAll(String) line: 234
    org.apache.lucene.index.IndexWriter.addDocument(Document) line: 1200
    org.dacapo.lusearch.Search.run() line: 56
  ]
}

jdk.ExecutionSample {
  startTime = 16:10:42.214 (2026-07-05)
  sampledThread = "main" (javaThreadId = 3)
  state = "STATE_RUNNABLE"
  stackTrace = [
    org.dacapo.lusearch.Search.run() line: 60
    org.dacapo.harness.TestHarness.main(String[]) line: 220
  ]
}

jdk.ExecutionSample {
  startTime = 16:10:42.225 (2026-07-05)
  sampledThread = "main" (javaThreadId = 3)
  state = "STATE_RUNNABLE"
  stackTrace = [
    java.lang.String.charAt(int) line: 1515
    org.apache.lucene.util.BytesRef.utf8ToString() line: 158
    org.dacapo.lusearch.Search.run() line: 62
  ]
}
"""


def test_aggregates_leaf_frame_counts_per_class():
    result = aggregate_execution_samples(SAMPLE_TEXT.splitlines())

    assert result.total_samples == 4
    # Leaf frames only: IndexWriter (x1), FSDirectory (x1), Search (x1), String (x1).
    assert result.samples_by_class["org.apache.lucene.index.IndexWriter"] == 1
    assert result.samples_by_class["org.apache.lucene.store.FSDirectory"] == 1
    assert result.samples_by_class["org.dacapo.lusearch.Search"] == 1
    assert result.samples_by_class["java.lang.String"] == 1
    # Deeper (non-leaf) frames must not be counted.
    assert "org.dacapo.harness.TestHarness" not in result.samples_by_class


def test_top_classes_ranks_by_sample_count():
    text = SAMPLE_TEXT + SAMPLE_TEXT  # double every sample
    result = aggregate_execution_samples(text.splitlines())
    top = result.top_classes(n=2)
    assert len(top) == 2
    assert all(entry["samples"] == 2 for entry in top)


def test_ignores_truncation_markers_and_blank_stacks():
    text = """\
jdk.ExecutionSample {
  stackTrace = [
    org.apache.lucene.index.IndexWriter.addDocument(Document) line: 1
    ...
  ]
}
"""
    result = aggregate_execution_samples(text.splitlines())
    assert result.total_samples == 1
    assert result.samples_by_class["org.apache.lucene.index.IndexWriter"] == 1


def test_classifier_first_matching_prefix_wins():
    clf = PackageClassifier(
        rules=[
            ("org.dacapo.", "main"),
            ("org.apache.lucene.", "library"),
            ("java.", "jdk"),
            ("jdk.", "jdk"),
        ],
        default_bucket="other",
    )
    assert clf.classify("org.dacapo.lusearch.Search") == "main"
    assert clf.classify("org.apache.lucene.index.IndexWriter") == "library"
    assert clf.classify("java.lang.String") == "jdk"
    assert clf.classify("com.example.Unknown") == "other"


def test_bucket_percentages_sum_to_100_and_split_main_vs_library():
    result = aggregate_execution_samples(SAMPLE_TEXT.splitlines())
    clf = PackageClassifier(
        rules=[
            ("org.dacapo.", "main"),
            ("org.apache.lucene.", "library"),
            ("java.", "jdk"),
        ],
        default_bucket="other",
    )
    counts = result.bucket(clf)
    # 2 lucene leaves -> library, 1 dacapo leaf -> main, 1 String leaf -> jdk.
    assert counts["library"] == 2
    assert counts["main"] == 1
    assert counts["jdk"] == 1

    pct = bucket_percentages(counts)
    assert abs(sum(pct.values()) - 100.0) < 1e-6
    assert abs(pct["library"] - 50.0) < 1e-6


def test_build_classifier_maps_driver_harness_library_and_jdk():
    clf = build_classifier("luindex")
    # The benchmark's own driver is the "main program".
    assert clf.classify("org.dacapo.luindex.Index") == "main"
    # Harness scaffolding (timing, MD5 of inputs, setup) is NOT the workload;
    # it must be split out so it can't masquerade as main-program time.
    assert clf.classify("org.dacapo.harness.Benchmark") == "harness"
    assert clf.classify("org.apache.lucene.index.IndexWriter") == "library"
    assert clf.classify("java.lang.String") == "jdk"
    assert clf.classify("jdk.internal.misc.Unsafe") == "jdk"
    # Any non-driver, non-harness, non-JDK package is external library code.
    assert clf.classify("net.example.Thing") == "library"


def test_build_classifier_any_third_party_is_library():
    # "library" is the default bucket, so every benchmark's framework code is
    # counted without an exhaustive per-benchmark prefix list.
    assert build_classifier("zxing").classify("com.google.zxing.qrcode.Decoder") == "library"
    assert build_classifier("sunflow").classify("org.sunflow.core.Scene") == "library"
    assert build_classifier("tomcat").classify("org.apache.catalina.core.StandardEngine") == "library"
    assert build_classifier("jython").classify("org.python.core.PyString") == "library"


def test_build_classifier_covers_secondary_libraries():
    # Benchmarks pull in more than one third-party library; all count as library.
    assert build_classifier("graphchi").classify(
        "org.apache.commons.math.linear.CholeskyDecompositionImpl") == "library"
    assert build_classifier("xalan").classify(
        "org.apache.xerces.impl.XMLNSDocumentScannerImpl") == "library"
    assert build_classifier("h2").classify(
        "org.apache.derbyTesting.system.oe.load.SimpleInsert") == "library"


def test_workload_percentages_excludes_harness_scaffolding():
    # Harness setup (e.g. getMD5) dwarfs a small run but is not the workload;
    # the workload split renormalizes over everything else.
    counts = {"harness": 1373, "main": 1, "library": 280, "jdk": 270, "other": 0}
    pct = workload_percentages(counts)
    assert "harness" not in pct
    assert abs(sum(pct.values()) - 100.0) < 1e-6
    # Of the actual workload (551 samples), library is the bulk.
    assert abs(pct["library"] - 100.0 * 280 / 551) < 1e-6


def test_cpu_table_formats_workload_split():
    from perf_harness.cpu_table import to_markdown, to_csv
    profiles = [{
        "benchmark": "luindex", "size": "default", "total_samples": 4777,
        "bucket_percent": {"harness": 30.2},
        "workload_percent": {"main": 0.1, "library": 75.1, "jdk": 24.8},
    }]
    md = to_markdown(profiles, "default")
    assert "| luindex | 4777 | 30.2 | 0.1 | 75.1 | 24.8 |" in md
    csv = to_csv(profiles)
    assert csv.splitlines()[0].startswith("benchmark,size,total_samples")
    assert "luindex,default,4777,30.20,0.10,75.10,24.80" in csv
