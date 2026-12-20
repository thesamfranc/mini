# Mini W fork CI

Keep `main` as an unmodified fast-forward mirror of `jetkvm/mini:main`. Use
`integration` as the fork's default branch. For an upstream submission, select
the firmware changes only. Leave this workflow and its operating notes in the fork.

## Setup

Disable the inherited `release-sync.yml`, `release-notify.yml`, `test-build.yml`
and `tests.yml` in the fork before opening PRs. Their jobs include production
publication and registry writes. Keep organization secrets and private runners
unavailable to this public fork. The replacement uses GitHub-hosted Ubuntu
runners, public fetches and no configured secrets. Changes to `integration`
must come from trusted maintainers after review, especially workflow changes.

A push to `codex/netbird`, a PR targeting `integration`, or a manual run with
**sync** off checks the selected revision. For PRs this is GitHub's test merge.
The checks cover the Docker host suite, UI checks, NetBird and OTA signature tests and
both Wi-Fi builds. The host target exports its test exit status separately. A
successful Docker invocation alone cannot pass that check.

Each build uploads an **unsigned** test artifact for 14 days. The name includes
the Git tree ID. Check `source.txt`, the run summary and `sha256sum -c SHA256SUMS`
after downloading. Checksums identify the files and do not authorize an update.
Only synthetic fixtures use ephemeral test signing keys. No firmware signing,
release upload, device access or rollout occurs here.

## Sync

The daily run at 05:27 UTC or a manual **sync** on `integration` compares the
mirror and upstream. An unchanged mirror skips the builds. The planner requires
the previous mirror to be an ancestor of both heads. History rewrites, conflicts
and changes to CI, the Dockerfile or its ignore list, or policy files stop the
run. The test jobs independently reconstruct and verify the planned merge tree.

Only the final sync job has contents write access. It runs on a separate runner,
never checks out project files and consumes no build artifacts. It checks the
heads again and requests a GitHub merge on a unique staging branch. The merge
must contain both inputs and its tree must equal the tested tree. An atomic
push fast-forwards both long-lived branches and removes only the staging ref
with a lease on its exact commit. If the upstream revision was already merged
manually, only the mirror needs advancing. The job checks both resulting heads.
No personal access token or follow-on push workflow is needed.

On failure, compare the run summary with the three live refs before retrying.
A stopped run may leave `ci/netbird-<run>-<attempt>` for inspection. Review
conflicts and guarded changes in an integration PR. When updating CI manually,
review both variants of the workflow files, preserve fork isolation and align
the mirror by a reviewed fast-forward. Never bypass branch rules. Rerun the
manual sync to check the resulting state. GitHub may pause scheduled runs on
inactive public repositories. Check the Actions status before relying on them.

CI cannot test Wi-Fi recovery, memory under capture load or boot rollback. Run
the device suites in `AGENTS.md` before proposing the firmware upstream.
