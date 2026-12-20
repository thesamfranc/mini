"""Run the ESP-IDF verification callback with the flags produced by mbedTLS."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
patch = root / "patches/esp-idf-6.0.2-crt-bundle-validity.patch"
assert f"apply_idf_patch(patches/{patch.name})" in (root / "cmake/netbird.cmake").read_text()
assert "CONFIG_MBEDTLS_HAVE_TIME_DATE=y" in (root / "sdkconfig.netbird.defaults").read_text()
source = Path("components/mbedtls/esp_crt_bundle/esp_crt_bundle.c")
sdk = Path(os.environ.get("IDF_PATH", "/nonexistent"))
if not (sdk / source).exists():
    print("SKIP ESP-IDF certificate validity test: needs IDF_PATH")
    raise SystemExit

with tempfile.TemporaryDirectory() as tmp:
    target = Path(tmp) / source
    target.parent.mkdir(parents=True)
    target.write_bytes((sdk / source).read_bytes())
    apply = ["git", "apply", "--whitespace=nowarn", str(patch)]
    if subprocess.run(apply + ["--reverse", "--check"], cwd=tmp, capture_output=True).returncode:
        subprocess.run(apply, cwd=tmp, check=True)
    text = target.read_text()
    start = text.index("int esp_crt_verify_callback(")
    (Path(tmp) / "callback.inc").write_text(text[start:text.index("\n}", start)+2])
    test = Path(__file__).with_suffix(".c").resolve()
    subprocess.run(["cc", "-std=c11", "-I", tmp, str(test), "-o", "verify"], cwd=tmp, check=True)
    subprocess.run(["./verify"], cwd=tmp, check=True)
print("ESP-IDF synthetic trust anchor and certificate validity checks passed")
