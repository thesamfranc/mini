# Mini W VPN selection

Build a Wi-Fi image with `docker buildx build --build-arg BOARD=wifi --build-arg VERSION=0.0.1 --build-arg NETBIRD=ON --output type=local,dest=build-netbird .`
or follow the [normal UI build](../README.md) and run
`idf.py -B build-netbird -DJETKVM_BOARD_VARIANT=wifi -DJETKVM_NETBIRD=ON build`.
Use separate build directories and ESP-IDF checkouts for each profile.
CMake patches files under `IDF_PATH` in place, including the [certificate
bundle fix](https://github.com/espressif/esp-idf/commit/0e03327f698a9e69217fde1a647f5b8d4f34fd94)
for time checks on synthetic trust anchors. Docker isolates the SDK changes.
Read [signed updates](netbird-ota.md)
before choosing the first image. No device has been qualified by a host build.

This profile provides NetBird and the native Tailscale client. It omits
standalone WireGuard and skips JetKVM Cloud registration and startup.
The normal build remains the default. The profile uses the board's SNTP
service, a single ESP-IDF lwIP stack and the P4's default continuous hardware
entropy source. Do not disable SAR ADC entropy. The C5 provides the uplink.
The overlay address belongs to the P4.

## Control Center

Open Control Center with the top button. The two VPN tiles show the NetBird
logo on the left and the Tailscale logo on the right. Tap Down to move
between them. The caption names the highlighted provider. Home shows the
last provider's logo and full name alongside its status.
Hold Down for 700 ms to select the highlighted network or
hold the selected one again to turn VPN off. Each change restarts the Mini,
briefly interrupting video and USB. Wait for OTA verification to finish
before switching. If a change is refused, check Home and retry after the
update or download finishes.

Only one client starts per boot. An upgrade without a selector keeps NetBird
and its existing enrollment. One NVS value stores the boot selection and
the last provider when off. Switching does not log out either account.
An invalid selection starts neither client. A failed connection never starts
the other client.
The hotspot screen keeps its setup information.

### Web UI

Open the Mini's Wi-Fi address from the same subnet and sign in with the
device password. In **Settings → Remote access → VPN mode**, choose **NetBird**,
**Tailscale** or **Off**. The same choice appears on both provider pages.
Confirm the restart. Video and USB briefly stop. Reopen the Wi-Fi address
after reboot to check the connection or finish first-time setup. The selected
mode shows which client starts, even if it still needs a login.
Switching and turning VPN off preserve both accounts. The selector is
unavailable over a tunnel, via the bearer API or without a local password.

### Private Tailscale access

Set a strong local password on a trusted LAN. Limit tailnet grants to the
intended controller and required KVM ports. Select Tailscale in the local web UI or on the Mini.
At **Needs login**, visit its LAN address, open Settings → Tailscale and
approve the browser login in the intended tailnet. Confirm the new machine
in the admin console. Use its tailnet IPv4 address to visit the web UI.
Verify a real video and input session, including relay-only connectivity
where direct UDP is unavailable. A connected control plane alone cannot
establish media reachability.

The device keeps its own node identity. No credentials ship in the image.
Reauthorize on key expiry or after logout. If disabled in the Tailscale
settings, enable it there again. Use VPN mode for normal switching.
The Tailscale web UI uses device authentication. The bearer API stays
exclusive to NetBird and NetBird peers cannot open the web UI. The
100.64.0.0/10 guard stays in force even with both clients off.

To reproduce the display checks, configure the [host renderer](../components/jetkvm_screen/tests/host_renderer)
with `-DJETKVM_NETBIRD=ON`, build the `jetkvm_ui_renderer` target and pass
an output directory. Set `TEST_TAILSCALE=1` for Tailscale and `TEST_OFF=1`
for either provider while off. See the [rendered states](mini-w-vpn.png).

## NetBird network requirements

Use an authorized device and network. Confirm custom firmware and KVM use
are permitted. Use an isolated peer group. Remove broad default grants and
grant TCP 80 only to peers requiring API access. Avoid
overlap with LAN networks. Allow DNS, SNTP, management and signal over
TLS with HTTP/2 ALPN, and the advertised TLS WebSocket relay on exactly `/relay`.
Use a DNS name for SNI with a certificate trusted by the ESP-IDF bundle.
Management enrollment rejects numeric addresses. Forward
gRPC and WebSocket upgrades through any reverse proxy. No incoming hotspot
port or router service is needed.

[netbird-lite 0.3.0](https://github.com/insight-it-gmbh/netbird-esp32/tree/3d416effdd8978b7388ccfba22440bfe13cbcec5)
uses IPv4, a one-use setup key and the first rels:// relay. Each peer needs
a common relay. The compatibility string is `0.59.0+mini.netbirdlite.0.3.0`.
Never use this string as evidence of desktop security updates or posture.

## Policy and limits

Use central groups and policies for both directions. The Mini accepts only
mapped IPv4 peers within its assigned subnet in 100.64.0.0/10. Reserve that
range for the tunnel even before sync. Wi-Fi cannot be a fallback for these
destinations. An overlapping LAN or relay address will be unreachable.
There is no static controller or HTTP-only tunnel filter. Existing enrollment
records retain their layout and keys. The old controller field is ignored.
Review central grants before upgrading, especially any default all-peer grant.

The profile supports 8 peers, 128 decoded ACL entries and 64 tracked flows.
Missing rules, incomplete initial sync, malformed rules and excess map capacity
close access. Check blocked and the serial log. A full flow table refuses new
flows. A refreshed map rechecks flows and a removed permission invalidates
the corresponding return path. Use single ports or inclusive ranges for TCP
and UDP. Return packets must match the tracked direction and endpoints.
ICMP supports echo requests and replies. Fragments, IPv4 options, IPv6,
other protocols, routed resources, subnet forwarding, exit nodes, direct ICE,
SSO and Rosenpass are outside this profile. Use peer addresses directly.
Only existing applications can originate traffic. No listener or download
service is added. Inbound UDP needs a socket explicitly bound to the tunnel.
Local UI, debugging and API authentication remain separate.

[NetBird 0.82.0](https://github.com/netbirdio/netbird/blob/v0.82.0/management/internals/controllers/network_map/controller/controller.go#L1206-L1252)
selects the DNS forwarder port across the account. This version meets the
0.59.0 threshold for 22054. Another old or unversioned peer can still
trigger 5353. The Mini observes the advertised port for diagnostics only.
It neither queries nor serves the overlay DNS forwarder. Compare an
existing domain resource on another peer before and after registration.
Use a separate test account for initial validation.

In on-demand mode a verified OFFER or permitted outbound packet wakes
a peer via Signal. One initial packet per peer can wait up to 12 seconds
for relay setup. Applications must handle loss and retry. GO_IDLE retires
the affected session. Management can also select eager connections.

## Web enrollment

On the same trusted Wi-Fi subnet, open the Mini’s local IPv4 address,
sign in with the device password and open
**Settings → Remote Access → NetBird**. Remote and passwordless sessions
cannot read enrollment data or change it. Use a trusted browser and a
secure connection. Opening the page does not change the selected VPN.

- Connect selects NetBird and stops Tailscale. If already enrolled, the
  device reuses its peer identity. Otherwise, after restart, open the local
  page again and enter the HTTPS management origin (no path) and a one-use
  setup key for a restricted peer group. The form clears the key on submit.
  Wait for Connected before relying on the link.
- Disconnect keeps the enrollment. Connect, disconnect and log out reboot
  the Mini and briefly interrupt HDMI and USB. Keep local recovery access.
- Log out while NetBird is selected to erase its local identity, including
  an incomplete enrollment. Revoke the peer and unused keys on the server
  separately. Check the management origin, Wi-Fi and server reachability
  before replacing a failed enrollment.

API access still requires a separate [token](api.md). NetBird peers cannot
open this settings page. The USB method below remains available for recovery.

## USB enrollment and operation

1. Set a strong local password and finish Wi-Fi setup on a trusted network.
   Enable [API access](api.md) and issue a short-lived least-privilege token.
   This profile restricts the HTTP API to NetBird even before enrollment.
   The local UI and other LAN services retain their existing settings.
   Isolate hotspot clients and keep local recovery access.
2. On the local UI enable USB debugging and restart. Connect a trusted
   workstation to **Power/EXT**. This port grants flash and debug access.
   Close serial monitors and disable terminal recording. Use Python with
   pyserial from the ESP-IDF environment.
3. Run `python3 tools/netbird/enroll.py PORT status`. Wait for wifi=1.
   Run the same command with `join` instead of `status`. Enter the HTTPS
   management origin without a path, and a
   fresh single-use key with a short expiry. The device never echoes the
   request. A starting acknowledgement means only that tasks started.
4. Check status and the management console. State 4 means a network map
   arrived. Expect relay=1. State 1 waits for time, 2 and
   3 connect and log in, 5 retries and 6 reports a fatal error. The IP
   includes its prefix. Check `signal=1`, `visible=N` (remote peers),
   `received` (raw firewall rules), `rules` (installed entries)
   and `blocked=0`. A malformed or truncated map can block access even in
   state 4. A zero block flag alone does not grant access. Check `mtu`
   (1280 unless the server supplies 577–1420) and relay `reconnects`.
   With an idle controller, `idle=1 peers=0` is normal. Trigger a read
   from the controller and check for `idle=0 peers=1`. Verify another
   read after idle and a full reconnect. Check `dnsport=22054` against
   the account baseline. Zero means missing or invalid data.
   Treat counters as last observations during outages.
   Use the address without the prefix in
   `http://<overlay-ip>/api/mcp`, `/api/rpc` and `/api/screenshot`.
   Use the same bearer authentication and roles as the LAN API. Keep
   bearer values in a protected client store. Never forward a token over
   the LAN in plaintext.
5. Turn off USB debugging, restart and verify reconnect. Only the management
   origin, registration flag and device identity persist
   in NVS. A device with physical flash access can expose the private key
   on unencrypted boards. Use only physically controlled devices. A lost
   or refused enrollment requires a fresh key after removal.
6. To remove or change enrollment, enable USB debugging as above, run
   `python3 tools/netbird/enroll.py PORT forget` and wait for reboot.
   Check saved=0 and revoke the peer and any unused setup key server-side.
   Revoke unused API credentials separately. Turn debugging off and restart.
   A factory reset also clears the namespace. Never assume a flash rewrite
   or switching OTA slots clears data.

The client reconnects internally after transport failure. A full client
restart requires a reboot. If a port disconnects before acknowledging a
command, inspect status before any retry. Status is diagnostic only.
Test a second permitted peer, an ungranted peer, one-way initiation, live
revocation, reconnect and map capacity in an isolated group. Keep installation
media on microSD. The HTTP dispatch hook limits NetBird requests to the existing API handler.
Enrollment uses authenticated local WebRTC control messages.

## Verification

Apply [the fork verification rule](../AGENTS.md) to the scenarios below.
Use synthetic accounts in an isolated simulation or on a recoverable
[bench](testing.md) for gaps in the model. Compare the default build
and the optional profile with capture, screenshot requests and relay reconnects
under load. Record internal heap low water, task stack margins, socket usage,
dropped packets, watchdogs and the OTA slot size. Check the following cases.

- Boot unprovisioned, delay time sync and Wi-Fi, reject an invalid certificate,
  reject an expired key, then enroll once. Confirm no secrets in logs.
- Verify MCP initialization, read-only RPC and screenshot on the controller.
  Reject API access via LAN IPv4 and IPv6 without sending a real token.
  Reject NetBird UI, WebSocket, ungranted ports, an unauthorized peer, removed ACL, expired
  or revoked tokens and disallowed roles. Verify local human control overrides.
- Switch hotspots, interrupt relay and management independently, rotate the
  network map and reboot without a setup key. Check that the peer identity
  survives, unauthorized access stays closed and no cloud session starts.
- Verify removal across reboot and run the [OTA and recovery tests](netbird-ota.md).

## Source and notices

The optional source archive is pinned by commit and SHA-256 in
`cmake/netbird.cmake`. The IDF 6 compatibility patch uses PSA hashes for
relay identification and the WebSocket handshake. The protocol algorithms
remain upstream implementations. The dependency is Apache-2.0 with separate
[third-party terms](https://github.com/insight-it-gmbh/netbird-esp32/blob/3d416effdd8978b7388ccfba22440bfe13cbcec5/THIRD_PARTY_NOTICES.md).
Run `bash tools/netbird/test.sh` with clang and compiler-rt on Linux after
ESP-IDF reconfiguration, or set `CJSON_DIR` to the managed cJSON source directory.
Include the generated work-netbird-notices directory and the project's
notices with any distributed binary.
