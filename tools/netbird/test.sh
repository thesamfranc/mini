#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
src=components/jetkvm_netbird
sed -n '/^uint8_t jetkvm_vpn_status(/,/^}/p' main/main.c > "$tmp/status.inc"
sed -n '/^bool jetkvm_vpn_restart_allowed(/,/^}/p' "$src/netbird.c" >> "$tmp/status.inc"
cc -std=c11 -Wall -Wextra -Werror -I"$tmp" -I"$src/include" -Icomponents/jetkvm_screen/include \
    -Icomponents/jetkvm_tailscale/tests/settings_host "$src/vpn.c" tools/netbird/test_vpn.c -o "$tmp/vpn"
"$tmp/vpn"
json=${CJSON_DIR:-managed_components/espressif__cjson/cJSON}
sed -n '/^bool jetkvm_access_on_wifi(/,/^}/p' components/jetkvm_access/jetkvm_access.c > "$tmp/web.inc"
sed -n '/^static bool join(/,/^static void reply(/{ /^static void reply(/!p; }' "$src/netbird.c" >> "$tmp/web.inc"
sed -n '/^bool require_no_rpc_params(/,/^}/p; /^static bool rpc_netbird_status(/,/^}/p; /^static bool rpc_vpn_select(/,/^}/p; /^static bool rpc_netbird_change(/,/^}/p' \
    components/control_protocol/jetkvm_control.c >> "$tmp/web.inc"
cc -std=c11 -Wall -Wextra -Werror -I"$tmp" -I"$src" -I"$src/include" -I"$json" \
    -Icomponents/control_protocol -Icomponents/control_protocol/include -Icomponents/jetkvm_screen/include \
    -Icomponents/jetkvm_tailscale/tests/settings_host "$src/policy.c" tools/netbird/test_web.c \
    "$json/cJSON.c" -lm -o "$tmp/web"
"$tmp/web"
ts=components/jetkvm_tailscale
cc -std=c11 -Wall -Wextra -Werror -Wno-sign-compare -DJETKVM_NETBIRD=1 \
    -I"$ts/tests/settings_host" -I"$ts/include" -Icomponents/control_protocol/include \
    -Icomponents/jetkvm_network_settings/include -Ithird_party/microlink/components/microlink/include \
    "$ts/tailscale_config.c" "$ts/tests/test_tailscale_worker.c" -o "$tmp/worker"
TEST_BROWSER_LOGIN=1 "$tmp/worker"
"$tmp/worker"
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
lib="$root/components/netbird_lite"
cc -std=c11 -Wall -Wextra -Werror -DCONFIG_NBL_CT_ENTRIES=64 -I"$lib/src" \
    tools/netbird/test_flows.c "$lib/src/nbl_acl.c" -o "$tmp/flows"
"$tmp/flows"
sed -n '
    /^static nbl_flows_t flows, candidate;/,/^} pending/p
    /^static bool permit(/,/^}/p
    /^static err_t wg_output(/,/^}/p
    /^static void up_cb(/,/^}/p
' "$lib/src/nbl_wg.c" > "$tmp/send.inc"
cc -std=c11 -Wall -Wextra -Werror -I"$tmp" -I"$lib/src" -DCONFIG_NBL_CT_ENTRIES=64 \
    tools/netbird/test_send.c "$lib/src/nbl_acl.c" -o "$tmp/send"
"$tmp/send"
# ESP-IDF v6.0.2 lwIP submodule
lwip="$tmp/lwip"
mkdir "$lwip"
curl -fsSL --retry 2 https://codeload.github.com/espressif/esp-lwip/tar.gz/fd432e4ee2cfb7f7f1c7eb7227e0173412e7b84e -o "$tmp/lwip.tar.gz"
echo "99edee6321fc4e77d279a22313013085ca0c4d90b82ca6f1f79bde6d8aae7780  $tmp/lwip.tar.gz" | shasum -a 256 -c -
tar -xzf "$tmp/lwip.tar.gz" --strip-components=1 -C "$lwip"
gc=-Wl,--gc-sections
if [[ $(uname) == Darwin ]]; then gc=-Wl,-dead_strip; fi
fixture=tools/netbird/lwip
cc -std=gnu11 -I"$tmp" -I"$fixture" -I"$lwip/src/include" -I"$lwip/contrib/ports/unix/port/include" -I"$lib/src" \
    -DCONFIG_NBL_CT_ENTRIES=64 -DCONFIG_NBL_MAX_PEERS=8 -ffunction-sections "$gc" -fsanitize=address,undefined \
    "$fixture/test.c" "$src"/{route,policy}.c "$lib/src/nbl_acl.c" \
    "$lwip/src/core"/{def,pbuf,mem,memp,inet_chksum,ipv4/ip4,ipv4/ip4_addr}.c -o "$tmp/route"
"$tmp/route"
sed -n '/^typedef struct {/,/^static enrollment_t config;/p; /^static esp_err_t load(/,/^}/p' "$src/netbird.c" > "$tmp/load.inc"
cc -std=c11 -I"$tmp" -I"$src" -fsanitize=address,undefined "$fixture/migration.c" "$src/policy.c" -o "$tmp/migration"
"$tmp/migration"
sed -n '
    /^static void set_state(/,/^}/p
    /^static peer_t \*peer_by_key(/,/^}/p
    /^static atomic_uint active_tags;/,/^}/p
    /^static bool peer_wake(/,/^}/p
    /^static void peer_sleep(/,/^}/p
    /^static void peer_mode(/,/^}/p
    /^static void sig_on_msg(/,/^}/p
    /^static void apply_peerconfig(/,/^}/p
    /^static void apply_map(/,/^}/p
' \
    "$lib/src/nbl_ctrl.c" > "$tmp/profile.inc"
sed -n '/^bool jetkvm_netbird_route(/,/^}/p' components/webrtc_transport/api_http.c >> "$tmp/profile.inc"
echo 'typedef int esp_err_t;' > "$tmp/esp_err.h"
cc -std=c11 -Wall -Wextra -Werror -I"$tmp" -I"$lib/include" -I"$lib/src" -I"$lib/vendor/nanopb" \
    -I"$lib/proto_gen" -DPB_FIELD_32BIT=0 tools/netbird/test_profile.c "$lib/src/nbl_netmap.c" \
    "$lib/src/nbl_acl.c" "$lib/proto_gen/"{nbl_mgmt,nbl_signal}.pb.c "$lib/vendor/nanopb/"{pb_decode,pb_common}.c -o "$tmp/profile"
"$tmp/profile"
mkdir -p work-netbird-notices
cp "$root"/{LICENSE,NOTICE,THIRD_PARTY_NOTICES.md} work-netbird-notices/
find "$root/components/netbird_lite/vendor" -iname '*license*' -type f | while read -r path; do
    cp "$path" "work-netbird-notices/$(basename "$(dirname "$path")")-$(basename "$path")"
done
bash "$root/tests/host/run.sh" 0
