# Independent SupraLink installer implementation plan

**Goal** — Install and update SupraLink as its own T24081I app. A parked user with genuine BoostDeck installed should see two menu entries and be able to launch either app.

**Baseline** — Main at `dd859b3` includes anonymous release downloads from PR #24. The Windows UI still requests BoostDeck, the Go installer publishes into its directory, and the native plugin starts its collector and reads its preferences there. The RHMI menu already displays “SupraLink.” [Issue #22](https://github.com/kchan438/supralink/issues/22)

**Migration decision** — Migrate settings and retire an old SupraLink entry only after positively identifying it. Preserve a genuine, mixed or unrecognized BoostDeck installation in place. On reinstall, the existing independent SupraLink preferences take precedence.

## 1. Give the native app its own identity

- [x] Start with a failing payload contract test in `tests/test_dashboard_package.py`. Expect `SupraLink.manifest`, `SupraLink.xml`, `SupraLink_ALL_Images.zip`, `libSupraLink.so` and `supralink-collector-qnx`. Verify the manifest's resource references and the menu label.
- [x] Inventory connectors in the staged T24081I firmware and bundled apps. Choose one distinct from BoostDeck's 100 and retain the installed-manifest collision check. Record the chosen value and the evidence in the test. Keep local RHMI state and action IDs intact.
- [x] Update the manifest, native plugin registration, worker path, preferences, gateway configuration and build/resource generators in `native/plugin/`, `native/supralink/` and `tools/build-native.sh`. Check runtime communication identifiers for conflicts when both workers are present. Compile the payload and inspect the resulting shared library and worker for old live paths.

## 2. Install, migrate and recover as one transaction

- [x] Extend `installer/supralink_test.go` with empty, genuine BoostDeck, verified legacy SupraLink and mixed/unknown directories. Exercise the production publication and recovery paths. Capture file contents, modes, settings and registrations before each run.
- [x] Update the embedded tree, app selection, connector checks, public request guard and button action in `installer/install.go`, `easy.go`, `fullscreen.go` and `index.html`. Verify ownership of any occupied SupraLink destination and fail before publication on an unrelated occupant or connector conflict.
- [x] Derive legacy fingerprints from verified distributed release payloads. Match immutable files as a set with an explicit list of permitted mutable files. Treat extra files, symlinks, unreadable files or mismatched digests as ambiguous. A matching name, menu caption or preference filename is insufficient.
- [x] Under the install lock, revalidate the relevant paths and ownership before mutation. Preserve regular `tire-profile` and `supralink.prefs` files, and generate the gateway configuration using the existing installer flow. Back up the verified legacy directory outside the active plugin tree and record both affected paths in recovery state. Inspect registration discovery so retirement removes exactly the old entry.
- [x] Inject failures after backup, new publication and legacy retirement. Recover and retry. Assert exact restoration after failure, one independent SupraLink entry after retry, preservation of genuine BoostDeck, and retention of newer standalone preferences. Run the Go suite from `installer/` with a POSIX shell available for transaction tests and check for skipped cases.

## 3. Distribute and verify the installer and update

- [x] Confirm PR #24 removed the “Private GitHub repository access” dropdown, the read-only GitHub token input and its submit handler from the installer UI.
- [x] Verify the UI embedded in each distributed Windows executable has no GitHub token dropdown or input. Exercise refresh and download without entering GitHub credentials.
- [x] Change the shared payload contract in `tools/dashboard_payload.py`, both Windows and dashboard packagers, and `installer/downloads.go`. Test embedded, fresh download and cached update paths. Recognize incompatible legacy archives and direct the user to a compatible package before contacting the head unit. Include a clear upgrade path for users of an older desktop installer.
- [x] Update the installation guide and build command examples. Build x64 and arm64 installers. Verify PE architecture, archived embedded file bytes, dashboard archive contents and the ZIP digest. Scan the distributed executables and unpacked assets for GitHub credentials without printing matching values.
- [ ] On a clean Windows profile or VM with no saved GitHub credentials or token variables, exercise both the distributed installer and a subsequent update. Verify the bundled install works offline and update requests carry no authorization header. Record the Windows environment and target used.
- [ ] For parked acceptance on T24081I, record both starting states, both app launches when BoostDeck is present, independent settings and collectors, and the result after a SupraLink update. Record host transaction tests, Windows distribution checks and actual head-unit observations separately.

## Validation results

- Stock T24081I manifests available for inspection used connector 17 (ActiveSeating) and 200 (SecurityMenu). The archived custom full-screen registrations extend through 242. SupraLink uses 243 and checks the installed writable manifests for conflicts.
- Fresh setup and upgrade from the previous desktop setup both passed in a clean Windows x64 Sandbox without GitHub credentials. The installed executable matched the archive, opened its offline release library and served the UI without the token dropdown. Both x64 and arm64 passed PE and embedded-file verification.
- On Linux, the production transaction scripts passed fresh installation, settings preservation, rollback and retry. Historical beta.1 through beta.4 release payloads and the beta.5 candidate each passed migration and rollback checks. Simulated publisher stops after backups, publication and commit recovered on the next install. The offline update test used an anonymously fetched dashboard with an equivalent, differently serialized manifest.
- The native host suite and installer browser tests passed. The saved legacy release now shows its tag and directs the user to the bundled or independent dashboard.
- The clean Windows test covered desktop setup and upgrade. Completing a vehicle installation and subsequent dashboard update from Windows, and launching SupraLink and genuine BoostDeck on a parked T24081I, still require a head unit.
