# SupraLink

Use the smallest set of available skills that covers the request. Search the knowledge index, existing docs and relevant implementation before external research. For trivial edits proceed directly. Use project and global skills together when their evidence or workflows complement each other.

| Request or symptom | Start with | Add when relevant |
| --- | --- | --- |
| ENET stops responding after an ignition cycle | bmw-hsfz, systematic-debugging | packet-analysis for a recorded connection |
| Compare successful and failed TCP handshakes | packet-analysis | bmw-hsfz for diagnostic framing |
| Read an ECU value or identify a diagnostic response | bmw-uds | bmw-hsfz for routing, automotive-research for undocumented values |
| Investigate CPxyVehicle, KOMBI or head-unit services | nbtevo-reverse-engineering, automotive-research | Ghidra CLI for authorized binaries |
| Head unit freezes or restarts | qnx-debugging, systematic-debugging | packet-analysis if evidence implicates the connection |
| Trace the MOST diagnostic tunnel | bmw-most | automotive-research for platform applicability |
| Subscribe to a CDS property | bmw-cds | vehicle-telemetry for freshness and units |
| Telemetry is blank, slow or switches sources | vehicle-telemetry | select bmw-hsfz, bmw-most or bmw-cds for the affected source and a profiler for the implemented language |
| Reproduce a failure without the car | ecu-simulator | affected transport skill |
| Deploy a requested verified build to the Pi | raspberry-pi-deployment | hardware-validation for target checks |
| Improve gauges or dashboard density | automotive-ui | vehicle-telemetry for stale or estimated gauges |
| Investigate a regression or check a substantial change | systematic-debugging for failures, code-review for significant diffs | verification-before-completion and relevant regression tests |
| Change a diagnostic parser | bmw-uds, test-driven-development | test partial and coalesced frames against local synthetic fixtures |
| Investigate platform evidence | automotive-research | hardware-validation for a parked-car verification plan |

For a recurring failure, identify the last successful operation and the first failed one. Compare working and failing logs, captures and interface state on a common timeline. Reproduce the supported hypothesis offline, then change the smallest implicated component. Record the regression result, failed experiments, and remaining vehicle check. A retry or timeout adjustment needs evidence from that timeline.

Treat skill selection as guidance. A request to research deployment, simulate a fault or evaluate routing grants no permission to contact hardware. Preserve read-only diagnostics and match each validation claim to its actual target and firmware.

## Rebuild the installer on NC-218

When the user says **“rebuild the installer”**, build the SupraLink-only T24081I Windows ZIP from the current checkout, including uncommitted changes. Preserve the working tree and skip the emulator. From a Windows-hosted chat, run the following steps in order.

1. **Build the native payload in Ubuntu.** NC-218 has a saved Codex approval for the PowerShell command below. Run it exactly as written in its own tool call with `sandbox_permissions: require_escalated` so it matches the approval. Run any diagnostics separately. The build prints the Clang and LLD versions it uses.

   ```powershell
   wsl.exe -d Ubuntu --cd /mnt/c/Users/Kevin.Desktop/Documents/GitHub/supralink --exec bash tools/build-native.sh
   ```

   If the approved command still reports a WSL launch error, use the same distro, checkout and approval scope with `/bin/true` in place of `bash tools/build-native.sh` to isolate the failure. Continue to packaging in the normal Windows sandbox only after the native build exits successfully.

2. **Package on Windows.** Run this block in one PowerShell invocation from the checkout root. It points the repo packager at the freshly compiled payload and uses the local Go toolchain and offline caches.

   ```powershell
   $ErrorActionPreference = 'Stop'
   $localGo = Join-Path $PWD 'build/toolchain/go/bin/go.exe'
   if (Test-Path -LiteralPath $localGo) { $env:GO = $localGo }
   $env:GOCACHE = Join-Path $PWD 'build/gocache'
   $env:GOMODCACHE = Join-Path $PWD 'build/modcache'
   $python = Join-Path $env:USERPROFILE '.cache/codex-runtimes/codex-primary-runtime/dependencies/python/python.exe'
   if (-not (Test-Path -LiteralPath $python)) { $python = (Get-Command python).Source }

   & $python tools/package-windows.py --payload build/native/BoostDeck
   if ($LASTEXITCODE -ne 0) { throw "Installer packaging failed (exit $LASTEXITCODE)." }

   $zip = Get-Item -LiteralPath 'build/SupraLink-Installer-T24081I-Fullscreen-Windows.zip'
   $zip.FullName
   (Get-FileHash -Algorithm SHA256 -LiteralPath $zip.FullName).Hash
   ```

3. **Verify and report.** Check the packager output for passing Go tests and the separate `x64` and `arm64` verification lines. Each line confirms the archived executable's PE architecture and a byte-for-byte match for its embedded payload files. Confirm the PowerShell hash matches the packager's ZIP digest. Report both architecture results, the absolute Windows ZIP path and its SHA-256. If a stage fails, diagnose that stage before reporting a build. A ZIP from an earlier run may still exist.
