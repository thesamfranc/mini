# PR Rules

- **Small, focused PRs:** one change per PR, no drive-by refactors.
- **No prose comments:** never narrate code or tests; comment only non-obvious hardware, memory, timing, or protocol constraints.
- **UI PRs:** include screenshots of each affected UI state in the PR description.
- **Verification in this fork:** For every change, including releases, OTA,
  networking, drivers and resource usage, count each behavior verified in a
  representative simulation as covered. Use host tests, rendered UI, emulated
  firmware or virtual peers as appropriate. Do not repeat covered checks on a
  device. Keep required CI, independent review and existing pass criteria.
  - Scope integration and end-to-end checks to the affected behavior and reuse
    evidence when the relevant inputs are unchanged. Include failure and
    recovery paths. For memory or load risks, check the relevant limits under
    load. Use the scenarios in `tools/combined_load` where applicable.
  - Record the tested revision, modeled inputs, results and gaps. A stubbed
    success cannot verify the behavior it replaces. Use real hardware only
    for remaining material gaps, such as physical timing not modeled by the
    emulator. Distinguish simulated behavior from a requested live deployment.
