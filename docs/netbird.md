# Mini W NetBird prototype

Build a Wi-Fi image with `docker buildx build --build-arg BOARD=wifi --build-arg VERSION=0.0.1 --build-arg NETBIRD=ON --output type=local,dest=build-netbird .`
or follow the [normal UI build](../README.md) and run
`idf.py -B build-netbird -DJETKVM_BOARD_VARIANT=wifi -DJETKVM_NETBIRD=ON build`.
Use separate build directories and ESP-IDF checkouts for each profile.
CMake patches files under `IDF_PATH` in place, including the [certificate
bundle fix](https://github.com/espressif/esp-idf/commit/0e03327f698a9e69217fde1a647f5b8d4f34fd94)
for time checks on synthetic trust anchors. Docker isolates the SDK changes.
Read [signed updates](netbird-ota.md)
before choosing the first image. No device has been qualified by a host build.

This profile replaces the stock tunnel clients and skips JetKVM Cloud
registration and startup. The existing UI still contains their controls.
The normal build remains the default. The profile uses the board's SNTP
service, a single ESP-IDF lwIP stack and the P4's default continuous hardware
entropy source. Do not disable SAR ADC entropy. The C5 provides the uplink.
The overlay address belongs to the P4.

## Network requirements

Use an authorized device and network. Confirm custom firmware and KVM use
are permitted. Use an isolated peer group. Remove broad default grants and
allow only the intended controller to reach the Mini on TCP 80. Avoid
overlap with LAN networks. Allow DNS, SNTP, management and signal over
TLS with HTTP/2 ALPN, and the advertised TLS WebSocket relay on exactly `/relay`.
Use a DNS name for SNI with a certificate trusted by the ESP-IDF bundle.
Management enrollment rejects numeric addresses. Forward
gRPC and WebSocket upgrades through any reverse proxy. No incoming hotspot
port or router service is needed.

[netbird-lite 0.3.0](https://github.com/insight-it-gmbh/netbird-esp32/tree/3d416effdd8978b7388ccfba22440bfe13cbcec5)
uses IPv4, a one-use setup key and the first rels:// relay. The controller
must use that relay too. No direct ICE, overlay DNS, routes, SSO or Rosenpass.
This fork implements a **relay-only responder** with wire compatibility
`0.59.0+mini.netbirdlite.0.3.0`. It is not the official desktop client.
Never use the compatibility version as evidence of a patched desktop
client or to satisfy a minimum-version security policy. Limit the map to
four peers and 32 inbound rules. The decoder understands port ranges,
but the device filter still permits only the HTTP port. Configure a
single destination port. Keep access and posture requirements intact.

[NetBird 0.82.0](https://github.com/netbirdio/netbird/blob/v0.82.0/management/internals/controllers/network_map/controller/controller.go#L1206-L1252)
selects the DNS forwarder port across the account. This version meets the
0.59.0 threshold for 22054. Another old or unversioned peer can still
trigger 5353. The Mini observes the advertised port for diagnostics only.
It neither queries nor serves the overlay DNS forwarder. Compare an
existing domain resource on another peer before and after registration.
Use a separate test account for initial validation.

In on-demand mode the Mini waits for a verified controller OFFER on
Signal, opens its WireGuard peer and answers via the shared relay.
An authenticated GO_IDLE removes that session. There are no outbound
connections to wake a peer from the Mini. Management can select an eager
connection, in which case the device also initiates offers.

## Enrollment and operation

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
   management origin without a path, the controller's overlay IPv4 and a
   fresh single-use key with a short expiry. The device never echoes the
   request. A starting acknowledgement means only that tasks started.
4. Check status and the management console. State 4 means a network map
   arrived. Expect relay=1. State 1 waits for time, 2 and
   3 connect and log in, 5 retries and 6 reports a fatal error. The IP
   includes its prefix. Check `signal=1`, `visible=1` (remote peers),
   `received` (raw firewall rules), `rules` (installed inbound entries)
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
   origin, controller IPv4, registration flag and device identity persist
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
The inbound packet filter requires a synchronized network map, the specified
source IPv4, unfragmented IPv4 TCP to the HTTP port and the library ACL.
The HTTP dispatch hook limits overlay requests to the existing API handler.
No new web provisioning route is added.

## Acceptance on a recoverable device

Run the [testing guide](testing.md) and the suites required by [AGENTS.md](../AGENTS.md),
including full integration, e2e and `tools/combined_load/run.sh <bench> --list=full`.
Use synthetic test accounts on an isolated bench. Compare the default build
and the optional profile with capture, screenshot requests and relay reconnects
under load. Record internal heap low water, task stack margins, socket usage,
dropped packets, watchdogs and the OTA slot size. Check the following cases.

- Boot unprovisioned, delay time sync and Wi-Fi, reject an invalid certificate,
  reject an expired key, then enroll once. Confirm no secrets in logs.
- Verify MCP initialization, read-only RPC and screenshot on the controller.
  Reject API access via LAN IPv4 and IPv6 without sending a real token.
  Reject overlay UI, WebSocket, unrelated ports, a second peer, removed ACL, expired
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
Run `bash tools/netbird/test.sh` with clang and compiler-rt on Linux.
Include the generated work-netbird-notices directory and the project's
notices with any distributed binary.
