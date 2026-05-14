"""Tests for the RSS poller (with injected status reader for macOS portability)."""
import threading
import time

from perf_harness.rss_poller import RssPoller, downsample, parse_vmrss_kb


def test_parse_vmrss_kb():
    status = "Name:\tjava\nVmRSS:\t  131072 kB\nVmSize:\t 1234 kB\n"
    assert parse_vmrss_kb(status) == 131072


def test_parse_vmrss_kb_missing_returns_none():
    assert parse_vmrss_kb("Name:\tfoo\n") is None


def test_downsample_short_input_returns_unchanged():
    samples = [(i * 1000, i * 100) for i in range(10)]
    out = downsample(samples, max_points=100)
    assert out == samples


def test_downsample_decimates_to_max_points():
    samples = [(i * 1000, i * 100) for i in range(10000)]
    out = downsample(samples, max_points=100)
    assert len(out) == 100
    assert out[0] == samples[0]
    assert out[-1] == samples[-1]


def test_poller_collects_samples_with_fake_reader():
    """Poller uses an injected reader so we can simulate /proc on macOS."""
    rss_values = iter([1000, 2000, 3000, 4000, 5000])
    seen = []

    def fake_reader(pid: int) -> str:
        try:
            v = next(rss_values)
            seen.append(v)
            return f"VmRSS:\t {v} kB\n"
        except StopIteration:
            return ""  # process gone

    poller = RssPoller(pid=12345, interval_ms=5, read_status=fake_reader)
    poller.start()
    time.sleep(0.05)  # let it sample a few times
    poller.stop()
    samples = poller.samples()
    assert len(samples) >= 3
    rss_kb = [rss for _t, rss in samples]
    assert all(r in {1000, 2000, 3000, 4000, 5000} for r in rss_kb)


def test_poller_peak_rss():
    rss_values = iter([1000, 5000, 2000, 3000])

    def fake_reader(pid: int) -> str:
        try:
            v = next(rss_values)
            return f"VmRSS:\t {v} kB\n"
        except StopIteration:
            return ""

    poller = RssPoller(pid=1, interval_ms=2, read_status=fake_reader)
    poller.start()
    time.sleep(0.05)
    poller.stop()
    assert poller.peak_rss_kb() == 5000
