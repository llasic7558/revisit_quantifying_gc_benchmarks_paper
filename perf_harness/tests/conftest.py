"""Shared pytest fixtures for perf_harness tests."""
from collections.abc import Callable
from pathlib import Path

import pytest


FIXTURES_DIR = Path(__file__).parent / "fixtures"


@pytest.fixture
def fixtures_dir() -> Path:
    return FIXTURES_DIR


@pytest.fixture
def fixture_text() -> Callable[[str], str]:
    def _read(name: str) -> str:
        return (FIXTURES_DIR / name).read_text()
    return _read
