# Signed Mini W updates

The NetBird profile can install an app image over HTTPS into the inactive
6 MiB slot. Each installation requires a manual request. CI produces unsigned
test artifacts and never signs, serves or installs updates. The production
signer belongs offline. No owner key is provisioned in the default build.

## First installation

Stock firmware trusts JetKVM's release key. Its current code also makes
signature exceptions for pinned versions and some prereleases. Do not rely on
these exceptions. Prepare the first installation locally over USB with
physical recovery access, a verified Mini W recovery image, matching partition
layout, stable power and a backup of settings. Check the actual board's boot
and flash protections before writing. Stop on any mismatch. Leave security
settings and eFuses unchanged.

For subsequent owner OTA, provision the **public** 40-hex primary fingerprint
in this first build. Use a dedicated OpenPGP v4 Ed25519 certification key
and an Ed25519 signing subkey with a publication-safe identity. Keep key
material and any identifying build inputs out of the public tree and CI.
Choose increasing semantic versions of at most 31 bytes. From a reviewed
checkout, build into a new private directory outside the repository.

```sh
docker buildx build --build-arg BOARD=wifi --build-arg NETBIRD=ON \
  --build-arg VERSION=0.1.0 --build-arg OTA_OWNER_FINGERPRINT="$ROOT_FPR" \
  --output "type=local,dest=$BUILD_DIR" .
```

With IDF directly, pass `-DJETKVM_OTA_OWNER_FINGERPRINT="$ROOT_FPR"` in
addition to the NetBird options. Verify the resulting image contains the
expected pin. A build without it can return to signed stock firmware but
needs local reinstallation to enable the owner channel.

## Prepare a later update

Build the next reviewed version with the same pin. Check the source revision,
build provenance, image size, SKU and version on a trusted host. Transfer
only the app image to the signing workstation. Use the complete signing
subkey fingerprint and a protected signing device. The staging tool reads
the public keyring and checks the detached signature, owner pin, firmware
digest and board marker before creating a new directory. It never uploads.

```sh
gpg --no-options --no-armor --digest-algo SHA256 \
  --local-user "${SIGNING_SUBKEY_FPR}!" --detach-sign jetkvm-mini.bin
python3 tools/netbird_ota.py jetkvm-mini.bin "$ROOT_FPR" \
  https://updates.example.org/mini-w "$NEW_OUTPUT_DIR"
```

Review the staged public key and all files before hosting them at the given
HTTPS base URL. Use a trusted certificate chain and serve static files with
Content-Length and no redirects. Return the JSON file `releases` for the
`/releases` request including its query string. The request contains the
device ID. Disable query logging. The owner endpoint must also serve
`keyserver/<UPPERCASE_PRIMARY_FINGERPRINT>` and the versioned app and
signature files. Do not put credentials in any URL.

## Install and recover

Keep local access enabled on an isolated maintenance network. Sign in to
the local UI over verified HTTPS and connect to the device. Use its
authenticated WebRTC data channel for the calls below. This works independently
of enrollment. LAN requests to `/api/rpc` are blocked in this profile.
Keep the ordinary MCP token at the minimum necessary scope.

On a trusted workstation with the repository's Playwright setup, pass the
connected page to [pageRpc](../tools/combined_load/runner/page.mjs) as in
the [OTA tests](../frontend/jetkvm-ui/e2e/mini/ota.ts). Run
`const rpc = pageRpc(page)`, confirm `await rpc("getUpdateApiUrl")` works,
then use `await rpc(method, params, 30000)` for each step separately.
Stop on error or timeout and inspect device state before any retry.

| Method | Params |
| --- | --- |
| `setUpdateApiUrl` | `{"url":"https://updates.example.org/mini-w"}` |
| `checkUpdateComponents` | `{"params":{"components":{"system":"0.1.1"}}}` |
| `tryUpdateComponents` | `{"params":{"components":{"system":"0.1.1"}}}` |

Substitute the exact reviewed version and inspect the check before requesting
installation. Check and install perform separate fetches. The feed selection
lasts until reboot. The installer requires synchronized time, HTTPS, the
Mini W marker, matching embedded version, SHA-256 and a valid signature,
including pinned and prerelease installs. Owner versions must increase.
This is application-level policy, with no eFuse anti-rollback guarantee.
A new primary key requires a new trusted bootstrap. The existing public-key
cache lasts up to 24 hours. Treat a compromised signer or feed as a reason
to stop updates and recover locally.

To return to stock, first arrange local recovery access, remove the NetBird
identity on the device and revoke the peer and temporary credentials at
their respective owners. Select `https://api.jetkvm.com` explicitly. Request
an exact, different, stable Mini W version in both calls. Only the JetKVM
release key applies to this URL, including an explicit downgrade. The stock
server must still offer that signed version, and its keyservers must be
reachable. Review stock settings after boot, including automatic updates
and cloud registration. If unavailable, use a verified manufacturer recovery
image and the matching USB recovery procedure. Never send a full flash image
through the app updater.

## Verification boundary

Run `bash tools/netbird_ota_test.sh` on Linux with a C compiler, OpenSSL
headers, GnuPG and Python 3. It tests the firmware signature verifier against
existing fixtures and stages a synthetic image using a disposable test key.
The synthetic image is unsuitable for flashing.

In simulation or on a recoverable Mini W, test rejection of a missing or wrong signature,
modified bytes, HTTP, wrong SKU, mismatched versions and owner downgrade.
Verify the running slot survives a failed download. Test a valid signed
update, a reset before app confirmation, and an explicit signed stock return.
ESP-IDF rollback is configured. The application confirms a pending image
after about ten seconds of userspace operation, independently of VPN health.
Verify Wi-Fi, authenticated API access, relay recovery and loss of unauthorized
access separately. Apply [the fork verification rule](../AGENTS.md) to integration,
end-to-end and load cases. Booting a prewritten slot tests startup and
confirmation. Verify the download and write path separately when affected.
