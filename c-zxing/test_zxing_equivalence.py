"""Equivalence tests: c-zxing vs Java ZXing on DaCapo benchmark images."""
import subprocess, os, csv, pytest
from pathlib import Path

SCRIPT_DIR = Path(__file__).parent
DACAPO = SCRIPT_DIR.parent / "dacapo-23.11-MR2-chopin"
ZXING_JAR = DACAPO / "jar" / "zxing" / "javase-3.5.2-jar-with-dependencies.jar"
GOLDEN_DIR = SCRIPT_DIR / "golden"
GOLDEN_TSV = GOLDEN_DIR / "decode_results.tsv"
DATA_DIR = DACAPO / "dat" / "zxing" / "benchmark"

HIT_MISS_AGREEMENT_MIN = 0.90
TEXT_MATCH_MIN = 0.90


def _ensure_golden():
    if GOLDEN_TSV.exists():
        return
    GOLDEN_DIR.mkdir(exist_ok=True)
    java_src = SCRIPT_DIR / "JavaZxingDecoder.java"
    javac = subprocess.run(
        ["javac", "-cp", str(ZXING_JAR), str(java_src)],
        capture_output=True, text=True, cwd=str(SCRIPT_DIR)
    )
    assert javac.returncode == 0, f"javac failed: {javac.stderr}"
    java = subprocess.run(
        ["java", "-cp", f"{ZXING_JAR}:{SCRIPT_DIR}", "JavaZxingDecoder",
         str(DATA_DIR), str(GOLDEN_TSV)],
        capture_output=True, text=True, cwd=str(SCRIPT_DIR)
    )
    assert java.returncode == 0, f"java failed: {java.stderr}"


def _ensure_c_results():
    binary = SCRIPT_DIR / "zxing"
    if not binary.exists():
        subprocess.run(["make", "-C", str(SCRIPT_DIR)], check=True)
    subprocess.run(
        [str(binary), "-s", "small", "--dump-results"],
        cwd=str(SCRIPT_DIR), check=True
    )


def _make_key(filepath):
    """Use dir/stem as key to avoid basename collisions (e.g. android-1/qrcode-1 vs android-2/qrcode-1)."""
    p = Path(filepath)
    return f"{p.parent.name}/{p.stem}"


def _parse_golden():
    results = {}
    with open(GOLDEN_TSV) as f:
        reader = csv.DictReader(f, delimiter='\t')
        for row in reader:
            key = _make_key(row['filepath'])
            text = row['text'].replace('\\n', '\n').replace('\\t', '\t').replace('\\r', '\r')
            # Strip trailing newline(s) for consistent comparison
            while text.endswith('\n') or text.endswith('\r'):
                text = text[:-1]
            results[key] = {
                'format': row['format'],
                'text': text,
                'found': row['format'] not in ('NOT_FOUND', 'LOAD_ERROR')
            }
    return results


def _parse_c_results():
    results = {}
    for img in DATA_DIR.rglob("*"):
        if img.suffix.lower() in ('.jpg', '.jpeg', '.png', '.gif', '.bmp'):
            key = _make_key(img)
            txt = img.with_suffix('.txt')
            if txt.exists():
                text = txt.read_text(newline='')
                # Strip trailing newline(s) that may differ between platforms
                while text.endswith('\n') or text.endswith('\r'):
                    text = text[:-1]
                results[key] = {'text': text, 'found': True}
            else:
                results[key] = {'text': '', 'found': False}
    return results


@pytest.fixture(scope="module")
def results():
    _ensure_golden()
    _ensure_c_results()
    java = _parse_golden()
    c = _parse_c_results()
    # Clean up .txt files
    for txt in DATA_DIR.rglob("*.txt"):
        txt.unlink()
    return java, c


def test_decode_count(results):
    java, c = results
    assert len(java) == len(c), f"Java processed {len(java)}, C processed {len(c)}"


def test_hit_miss_agreement(results):
    java, c = results
    common = set(java.keys()) & set(c.keys())
    agree = sum(1 for k in common if java[k]['found'] == c[k]['found'])
    ratio = agree / len(common) if common else 0
    print(f"\nHit/miss agreement: {agree}/{len(common)} = {ratio:.1%}")
    for k in sorted(common):
        if java[k]['found'] != c[k]['found']:
            print(f"  {k}: Java={'found' if java[k]['found'] else 'miss'}, C={'found' if c[k]['found'] else 'miss'}")
    assert ratio >= HIT_MISS_AGREEMENT_MIN, \
        f"Hit/miss agreement {ratio:.2%} < {HIT_MISS_AGREEMENT_MIN:.0%}"


def test_decoded_text_match(results):
    java, c = results
    common = set(java.keys()) & set(c.keys())
    both_found = [k for k in common if java[k]['found'] and c[k]['found']]
    if not both_found:
        pytest.skip("No images decoded by both")
    matches = sum(1 for k in both_found if java[k]['text'] == c[k]['text'])
    ratio = matches / len(both_found)
    print(f"\nText match: {matches}/{len(both_found)} = {ratio:.1%}")
    for k in sorted(both_found):
        if java[k]['text'] != c[k]['text']:
            print(f"  {k}: Java='{java[k]['text'][:50]}', C='{c[k]['text'][:50]}'")
    assert ratio >= TEXT_MATCH_MIN, \
        f"Text match {ratio:.2%} < {TEXT_MATCH_MIN:.0%}"
