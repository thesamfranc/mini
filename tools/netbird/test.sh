#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
src=components/jetkvm_netbird
cc -std=c11 -Wall -Wextra -Werror -I"$src" "$src/policy.c" tools/netbird/test_policy.c -o "$tmp/policy"
"$tmp/policy"
revision=$(awk '/^set\(revision / {print substr($2,1,40)}' cmake/netbird.cmake)
digest=$(awk '/^set\(digest / {print substr($2,1,64)}' cmake/netbird.cmake)
curl -fsSL --retry 2 "https://codeload.github.com/insight-it-gmbh/netbird-esp32/tar.gz/$revision" -o "$tmp/source.tar.gz"
echo "$digest  $tmp/source.tar.gz" | shasum -a 256 -c -
tar -xzf "$tmp/source.tar.gz" -C "$tmp"
root="$tmp/netbird-esp32-$revision"
patch="$PWD/patches/netbird-lite-idf6.patch"
(cd "$root" && git apply "$patch")
mkdir -p work-netbird-notices
cp "$root"/{LICENSE,NOTICE,THIRD_PARTY_NOTICES.md} work-netbird-notices/
find "$root/components/netbird_lite/vendor" -iname '*license*' -type f | while read -r path; do
    cp "$path" "work-netbird-notices/$(basename "$(dirname "$path")")-$(basename "$path")"
done
bash "$root/tests/host/run.sh" 0
