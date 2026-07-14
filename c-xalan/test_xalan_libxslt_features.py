# benchmarks/c-xalan/test_xalan_libxslt_features.py
"""Focused full-XSLT checks for the optional libxslt backend."""
import subprocess
from pathlib import Path

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import compile_java, normalize_html, run_java


BENCHMARK_DIR = Path(__file__).parent
XALAN_BIN = BENCHMARK_DIR / "xalan"


FEATURE_CASES = {
    "sort": {
        "input.xml": """<items><item name="b"/><item name="a"/><item name="c"/></items>""",
        "xmlspec.xsl": """<?xml version="1.0"?>
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="text"/>
  <xsl:template match="/">
    <xsl:for-each select="/items/item">
      <xsl:sort select="@name"/>
      <xsl:value-of select="@name"/><xsl:text>,</xsl:text>
    </xsl:for-each>
  </xsl:template>
</xsl:stylesheet>
""",
    },
    "key": {
        "input.xml": """<items><item id="a" name="Alpha"/><item id="b" name="Beta"/></items>""",
        "xmlspec.xsl": """<?xml version="1.0"?>
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="text"/>
  <xsl:key name="by-id" match="item" use="@id"/>
  <xsl:template match="/">
    <xsl:value-of select="key('by-id', 'b')/@name"/>
  </xsl:template>
</xsl:stylesheet>
""",
    },
    "include": {
        "input.xml": """<root/>""",
        "parts/include.xsl": """<?xml version="1.0"?>
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:template name="included-fragment">included</xsl:template>
</xsl:stylesheet>
""",
        "xmlspec.xsl": """<?xml version="1.0"?>
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:include href="parts/include.xsl"/>
  <xsl:output method="text"/>
  <xsl:template match="/">
    <xsl:call-template name="included-fragment"/>
  </xsl:template>
</xsl:stylesheet>
""",
    },
    "import-precedence": {
        "input.xml": """<root/>""",
        "base.xsl": """<?xml version="1.0"?>
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:template match="/root">imported</xsl:template>
</xsl:stylesheet>
""",
        "xmlspec.xsl": """<?xml version="1.0"?>
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:import href="base.xsl"/>
  <xsl:output method="text"/>
  <xsl:template match="/root">override</xsl:template>
</xsl:stylesheet>
""",
    },
    "namespace-match": {
        "input.xml": """<src:root xmlns:src="urn:test"><src:item code="n"/></src:root>""",
        "xmlspec.xsl": """<?xml version="1.0"?>
<xsl:stylesheet version="1.0"
    xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
    xmlns:src="urn:test">
  <xsl:output method="text"/>
  <xsl:template match="/src:root/src:item">
    <xsl:value-of select="@code"/>
  </xsl:template>
</xsl:stylesheet>
""",
    },
    "copy-of": {
        "input.xml": """<root><item><child attr="v">text</child></item></root>""",
        "xmlspec.xsl": """<?xml version="1.0"?>
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="xml" omit-xml-declaration="yes"/>
  <xsl:template match="/">
    <copy><xsl:copy-of select="/root/item/child"/></copy>
  </xsl:template>
</xsl:stylesheet>
""",
    },
    "output-method": {
        "input.xml": """<root><a>Alpha</a><b>Beta</b></root>""",
        "xmlspec.xsl": """<?xml version="1.0"?>
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="text"/>
  <xsl:template match="/">
    <xsl:value-of select="/root/a"/><xsl:text>|</xsl:text><xsl:value-of select="/root/b"/>
  </xsl:template>
</xsl:stylesheet>
""",
    },
    "xpath-axes-functions": {
        "input.xml": """<root><item name="alpha" n="1"/><item name="beta" n="2"/><item name="gamma" n="3"/><group><value>  spaced  </value></group></root>""",
        "xmlspec.xsl": """<?xml version="1.0"?>
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="text"/>
  <xsl:template match="/">
    <xsl:value-of select="/root/item[1]/following-sibling::item[1]/@name"/>
    <xsl:text>|</xsl:text>
    <xsl:value-of select="/root/item[3]/preceding-sibling::item[1]/@name"/>
    <xsl:text>|</xsl:text>
    <xsl:value-of select="sum(/root/item/@n)"/>
    <xsl:text>|</xsl:text>
    <xsl:value-of select="contains(/root/item[2]/@name, 'et')"/>
    <xsl:text>|</xsl:text>
    <xsl:value-of select="string-length(normalize-space(/root/group/value))"/>
  </xsl:template>
</xsl:stylesheet>
""",
    },
}


def _ensure_c_binary():
    if not XALAN_BIN.exists():
        subprocess.run(["make", "-C", str(BENCHMARK_DIR)], check=True, capture_output=True)
    if not XALAN_BIN.exists():
        pytest.skip("C xalan binary not found after make")


def _write_case(case_dir, files):
    for rel_path, content in files.items():
        path = case_dir / rel_path
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content)


def _collect_single_output(directory):
    files = sorted(Path(directory).glob("*.html"))
    assert len(files) == 1, f"expected one output file in {directory}, found {files}"
    return files[0].read_text()


def _run_java(case_dir, out_dir):
    compile_java(BENCHMARK_DIR / "XalanTransformer.java", outdir=BENCHMARK_DIR)
    out_dir.mkdir(parents=True, exist_ok=True)
    run_java(str(BENCHMARK_DIR), "XalanTransformer", [str(case_dir), str(out_dir)])
    return _collect_single_output(out_dir)


def _run_libxslt(case_dir, out_dir):
    _ensure_c_binary()
    out_dir.mkdir(parents=True, exist_ok=True)
    result = subprocess.run(
        [str(XALAN_BIN), "--engine", "libxslt", "--data", str(case_dir),
         "-r", "1", "-t", "1", "--output", str(out_dir)],
        capture_output=True, text=True, cwd=str(BENCHMARK_DIR),
    )
    if result.returncode != 0 and "not built with libxslt support" in result.stderr:
        pytest.skip(result.stderr.strip())
    assert result.returncode == 0, result.stderr + result.stdout
    return _collect_single_output(out_dir)


@pytest.mark.parametrize("case_name", sorted(FEATURE_CASES))
def test_libxslt_feature_matches_java_xalan(case_name, tmp_path):
    case_dir = tmp_path / case_name
    _write_case(case_dir, FEATURE_CASES[case_name])

    java_text = _run_java(case_dir, tmp_path / "java")
    c_text = _run_libxslt(case_dir, tmp_path / "c")

    assert normalize_html(c_text) == normalize_html(java_text)
