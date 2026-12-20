#!/usr/bin/env python3
"""Stage an already signed owner update offline. No upload or device access."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile


def require(condition, reason):
    if not condition:
        raise SystemExit(reason)


def verify(image, signature, root):
    gpg = ["gpg", "--no-options", "--batch", "--no-auto-key-retrieve"]
    public = subprocess.check_output(gpg + ["--armor", "--export", root])
    require(0 < len(public) <= 8192, "missing or oversized public key")
    with tempfile.TemporaryDirectory() as tmp:
        gpg += ["--homedir", tmp]
        subprocess.run(gpg + ["--import"], input=public, check=True, stderr=subprocess.PIPE)
        sig = Path(tmp) / "image.sig"
        sig.write_bytes(signature)
        status = subprocess.run(gpg + ["--status-fd", "1", "--verify", str(sig), "-"],
                                input=image, capture_output=True, check=True).stdout
        records = [line.split() for line in status.decode().splitlines()]
        require(not any(row[1] in ("EXPKEYSIG", "EXPSIG", "REVKEYSIG") for row in records),
                "expired or revoked signature")
        valid = [row for row in records if row[1] == "VALIDSIG"]
        require(len(valid) == 1 and len(valid[0]) == 12, "one full OpenPGP signature required")
        row = valid[0]
        require(row[11] == root and row[2] != root and row[6] == "4" and row[8] == "22"
                and row[9] in ("8", "9", "10") and row[10] == "00",
                "expected an Ed25519 v4 signing subkey of the pinned primary key")
    return public


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path, help="app .bin with adjacent .bin.sig")
    parser.add_argument("root", type=str.upper, help="public primary fingerprint")
    parser.add_argument("base", help="HTTPS base URL without a trailing slash")
    parser.add_argument("out", type=Path, help="new directory outside the source tree")
    args = parser.parse_args()
    require(re.fullmatch(r"[A-F0-9]{40}", args.root), "invalid primary fingerprint")
    require(re.fullmatch(r"https://[A-Za-z0-9.-]+(:[0-9]+)?(/[A-Za-z0-9._-]+)*", args.base)
            and len(args.base) < 192, "expected a credential-free HTTPS URL")
    image = args.image.read_bytes()
    signature = Path(str(args.image) + ".sig").read_bytes()
    require(352 <= len(image) <= 0x600000 and image[0] == 0xE9
            and image[288:].startswith(b"JKSKjetkvm-mini-wireless\0")
            and image[80:].startswith(b"jetkvm-mini\0"), "expected a Mini W app image")
    require(image[23] == 1 and hashlib.sha256(image[:-32]).digest() == image[-32:],
            "incorrect ESP image digest")
    require(args.root.encode() + b"\0" in image and
            b"95A08E7462C7E6157D8EEA2071E006566B35DE9E" not in image,
            "missing owner pin or bench image")
    require(0 < len(signature) <= 1024 and signature[0] & 128, "expected a binary signature")
    version = image[48:80].split(b"\0")[0].decode("ascii")
    require(len(version) < 32 and re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+(-[A-Za-z0-9.-]+)?", version),
            "expected a release version")
    public = verify(image, signature, args.root)
    name = f"jetkvm-mini-{version}.bin"
    url = f"{args.base}/{name}"
    metadata = dict(systemVersion=version, systemUrl=url, systemSigUrl=url + ".sig",
                    systemHash=hashlib.sha256(image).hexdigest())
    args.out.mkdir(mode=0o700)
    (args.out / "keyserver").mkdir()
    (args.out / "keyserver" / args.root).write_bytes(public)
    (args.out / name).write_bytes(image)
    (args.out / (name + ".sig")).write_bytes(signature)
    (args.out / "releases").write_text(json.dumps(metadata) + "\n")


if __name__ == "__main__":
    main()
