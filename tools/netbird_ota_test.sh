#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."
bash components/jetkvm_ota/tests/run_host_test.sh --netbird

GNUPGHOME="$(mktemp -d)"
export GNUPGHOME
trap 'gpgconf --kill all; rm -rf "$GNUPGHOME"' EXIT
gpg=(gpg --no-options --batch --quiet --pinentry-mode loopback --passphrase "")
"${gpg[@]}" --quick-gen-key "Ephemeral test root" ed25519 cert 1d
root="$(gpg --list-keys --with-colons | awk -F: '/^fpr:/{print $10}')"
"${gpg[@]}" --quick-add-key "$root" ed25519 sign 1d
image="$GNUPGHOME/test.bin"
python3 -B - "$image" "$root" <<'PY'
import hashlib, pathlib, sys
app = bytearray(352)
app[0], app[23] = 0xe9, 1
app[48:53] = b"1.0.0"
app[80:91] = b"jetkvm-mini"
app[288:312] = b"JKSKjetkvm-mini-wireless"
app.extend(sys.argv[2].encode() + b"\0")
pathlib.Path(sys.argv[1]).write_bytes(app + hashlib.sha256(app).digest())
PY
"${gpg[@]}" --detach-sign "$image"
stage=(python3 -B tools/netbird_ota.py "$image" "$root" https://updates.example)
"${stage[@]}" "$GNUPGHOME/feed"
test -s "$GNUPGHOME/feed/keyserver/$root"
grep -q '"systemVersion": "1.0.0"' "$GNUPGHOME/feed/releases"
printf x >> "$image"
if "${stage[@]}" "$GNUPGHOME/invalid" 2>/dev/null; then
    echo "Damaged app accepted" >&2
    exit 1
fi
echo "Owner package checks passed"
