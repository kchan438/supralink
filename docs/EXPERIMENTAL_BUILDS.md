# Experimental T24081I packages

Use these downloads for testing a reviewed branch in the public `kchan438/supralink` repository. They contain executable code. Only run or import a revision you trust. A matching checksum identifies the downloaded bytes and cannot authenticate the author or establish vehicle compatibility.

| Goal | How to run it | Result |
| --- | --- | --- |
| Check a change | Open or update a same-repository PR, or push to `main` | **SupraLink checks** tests the native code on Linux and verifies packaging. No downloads. |
| Download a test build | Run **Experimental packages** on a branch containing the workflow | A dashboard ZIP and a portable Windows ZIP for the selected revision. |
| Compile changed QNX code | [Build locally](#rebuild-locally-after-native-changes) with the private inputs | Fresh ARM binaries and both ZIPs. |

## Request a build

1. Once the workflow is on the default branch, open **Actions → Experimental packages → Run workflow**. Select the same-repository branch to test. The branch must also contain the workflow. No fork is needed.
2. For a particular revision, paste the full 40-character commit SHA into **expected_sha**. A mismatch stops the run. Leave it blank to use the branch tip at dispatch. Checkout stays pinned to that commit if the branch moves during the run.
3. Open the successful run. Confirm the full SHA in its summary and download either ZIP from **Artifacts** within one day. Each filename includes the commit and run attempt. Compare its SHA-256 with the summary, for example with `Get-FileHash -Algorithm SHA256 -LiteralPath .\download.zip` using the actual filename.
4. For **Dashboard**, select the ZIP directly with **Add local build…** in a current installer. For **Portable-Windows**, extract the entire ZIP and open `SupraLink/Open SupraLink Installer.cmd`. It contains both x64 and ARM64. Confirm the selected build before installing, especially if the installer also lists online releases.

From a clean checkout of a branch already pushed to this repository, you can also run the following in Bash. The SHA check stops the build if the branch on GitHub differs from your local commit.

```bash
gh workflow run experimental.yml --repo kchan438/supralink \
  --ref "$(git branch --show-current)" -f expected_sha="$(git rev-parse HEAD)"
```

GitHub requires [write access for manual dispatch](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/manually-run-a-workflow). A maintainer can run it for a contributor. [Signed-in readers can download artifacts](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/download-workflow-artifacts), so treat both ZIPs as public. The job runs only on branches of this public repository using a [standard hosted Ubuntu runner](https://docs.github.com/en/billing/concepts/product-billing/github-actions). It disables Go caching and uploads only the two ZIPs. Push and PR checks remain separate.

## What the runner builds

The workflow packages the six dashboard files committed in `installer/payload/SupraLink`. It verifies the source fingerprint and all six file hashes in `installer/native.sha256`, checks the ARM binaries and their shared data format, and validates the layout and resources. It tests the Go installer, builds both portable Windows executables, then checks the launcher, architectures, embedded files and matching dashboard files in both ZIPs before upload.

The hosted job does **no QNX compilation**. A stale or missing bundle stops packaging. The fingerprint detects accidental mismatches for the inputs listed in `native_stamp`. Include new build dependencies there when adding them. Never regenerate the stamp just to pass the check.

## Rebuild locally after native changes

Use a clean, trusted checkout of the revision on Ubuntu or WSL with Clang/LLD, binutils, G++, zlib development files, Python 3 with Pillow and the Go version in `installer/go.mod`. Set `STAGED_ROOT` to the private staged T24081I runtime and `SUPRALINK_LOCAL_INPUTS` to the local directory containing `libc-imports.S` and the five startup objects in `crt/`. Keep these inputs off GitHub and out of artifacts. Review branch scripts before giving them access to local files.

From the checkout root, replace the two example paths with your local directories. The subshell stops at the first failure.

```bash
(
set -e
export STAGED_ROOT=/path/to/staged-root
export SUPRALINK_LOCAL_INPUTS=/path/to/local-inputs
bash tools/build-native.sh
go -C installer mod download
python3 tools/package-dashboard.py --payload build/native/SupraLink
python3 tools/package-windows.py --payload build/native/SupraLink
python3 tools/verify_test_packages.py --local
)
```

Use `build/SupraLink-Dashboard.zip` and `build/SupraLink-Installer-T24081I-Fullscreen-Windows.zip` only after all steps succeed. Old ZIPs may survive a failed command. If you lack the local prerequisites, ask a maintainer to rebuild the reviewed revision. For future hosted builds, follow the bundled payload instructions in the [README](../README.md) from the same successful build and verify the bundled packages again.

Official releases always require explicit approval from the repository owner. This workflow has read-only repository access and cannot publish a release. It creates no tags, uses no signing keys and never runs on a release event.
