# SupraLink public release plan

**Goal** — Publish a standalone SupraLink release with the five fixed dashboard pages and full-screen view for NBTevo_T24081I at 1280 × 480. Use a SupraLink Git tag and its GitHub Release as the version and change record. Keep upstream iDriveDeck releases available for individual feature review.

### 1. Establish what can ship

- [ ] Inventory the source tree, reachable Git history and actual installer ZIP separately. Cover the historical ZIP in `packages/`, native libraries and workers, artwork and fonts, Go dependencies, and anything originating in a firmware dump or SDK. Record source, revision, owner, terms, required notices and which artifact contains each item. Check history for credentials, vehicle identifiers and local research links before changing visibility.
- [ ] Keep [the original MIT notice](../../../LICENSE) and document MIT for new SupraLink-owned work with the owner's chosen attribution. Check all applicable notices into source and verify the license files shipped inside the ZIP.
- [ ] Trace the full-screen Screen interface and artwork in the candidate source and binary. The repository includes [NBT-AAD terms](../../../windows/Licenses/NBT-AAD-LICENSE.md) and a [required notice](../../../windows/Licenses/NBT-AAD-NOTICE.txt). The candidate renderer dynamically loads QNX Screen from the head unit. Calling that API and copying licensed implementation material are separate provenance questions. If covered material is required, obtain a compatible grant or replace the affected material with an independently sourced implementation to offer a fully open-source build. A mixed-license release requires accurate component-level terms and a redistribution basis for everything included.
- [ ] Keep firmware libraries and SDK inputs local unless redistribution rights are documented. Document how someone with the required inputs can build the tagged source. If existing history includes material that cannot be published, prepare a reviewed source export and retain the original privately.

### 2. Make the public build usable

- [ ] In the release README and Windows guide identify the supported firmware, resolution, installation steps, backup location and verified recovery procedure. Explain the shared BoostDeck slot. A reader should be able to determine compatibility before starting installation.
- [ ] Keep layout fixed. Document the available owner settings. Ship the [tire profile guide](../../TIRE_PROFILES.md) and track catalog expansion and manual controls in [issue #2](https://github.com/kchan438/supralink/issues/2). The existing three estimated presets can be documented independently of that feature.
- [ ] Integrate the intended full-screen changes into the release candidate. Build from its exact clean commit, run the host suite and check the Windows x64 and ARM64 executable architecture, embedded payloads and ZIP SHA-256. On the target car, record install, menu entry, full-screen toggle, knob, Back, live/stale telemetry and rollback results separately from offline tests.

### 3. Publish by tag when approved

- [ ] For the first candidate, choose an independent version such as `v0.1.0-beta.1`. Create the release tag on the tested commit. Subsequent tags use the previous SupraLink tag as the comparison point.
- [ ] Draft a GitHub Release. Generate the PR list with [.github/release.yml](../../../.github/release.yml), then summarize the user-visible changes, target firmware, physical validation, known limitations and recovery notes. The first release needs a hand-written baseline because prior work predates the tag. Direct commits merit a manual check against the tag comparison.
- [ ] Attach the verified installer ZIP and a SHA-256 for that exact archive. Confirm the release download matches the recorded digest. Publish the beta when the owner approves public visibility and distribution.
- [ ] For future upstream releases, review the [iDriveDeck release feed](https://github.com/inotbarnacle/iDriveDeck/releases.atom). Track chosen features by upstream tag, attribution, licensing and a Supra-specific acceptance check before including them in SupraLink's notes.
