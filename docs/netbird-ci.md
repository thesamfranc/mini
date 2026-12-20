# Mini W fork CI

Keep `main` as a fast-forward mirror of `jetkvm/mini:main`. Use `integration`
as the fork's default branch. For an upstream submission, select only the
relevant firmware changes.

## Execution

All Actions workflows in this public fork are disabled. The hosted workflows
in this tree are historical references. Leave them disabled, including after
upstream syncs. Never register a private runner or add deployment credentials
to this fork. Opening a public pull request cannot select a worker build.

The owner's daily check compares the upstream and integrated trees against
the last approved release. Documentation alone does not require an OTA.
For firmware changes, the private release repository pins a reviewed source
commit and its Git archive digest. Private self-hosted workers verify the pin
before running any code. They run host and browser tests, NetBird and signed
update checks and both wireless builds. The host test status is checked
separately from the Docker exit status. Test artifacts are unsigned.

## Integration and delivery

Require fast-forward ancestry of the upstream mirror and review the proposed
merge tree. Stop on conflicts or history rewrites. Review changes to CI,
build controls, policy, identity persistence, signing, bootloader and
partition layout before promotion. Reject untrusted submissions. Verify the
integrated source matches the approved build input.

Only a successful private main build of the current reviewed revision is
eligible for [owner signing](netbird-ota.md). The signing host verifies the
release inputs, uses an isolated signing environment and publishes the signed
application before the manifest. The serving host holds no private signing
key. A separate scheduled check retrieves the published application, verifies
its hash, version, certificate and signature, and reports missing releases.
Verify device installation separately when required by the task.
