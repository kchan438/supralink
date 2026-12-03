# SupraLink installer

Installs the six-page SupraLink dashboard for NBTevo_T24081I and the 1280 × 480 panel. SupraLink uses its historical BoostDeck plugin directory.

## Prepare for an offline installation

Run **SupraLink-Setup-Windows.exe** once on Windows x64 or ARM64. Setup adds **SupraLink Installer** to your Start menu. If the app asks for WebView2, install the [Microsoft Edge WebView2 Evergreen Runtime](https://developer.microsoft.com/microsoft-edge/webview2/), then reopen the app.

While the laptop has internet access, open **Private GitHub repository access** and enter a token with read-only Contents access to the private SupraLink repository. Choose **Refresh releases**, select a version, then **Download for offline use**. This saves the selected dashboard ZIP (or the original Windows installer ZIP for an older release), verifies its GitHub SHA-256 digest, and prepares its dashboard files. Expand **Saved release file** for the path.

Downloading a release also refreshes the firmware compatibility chart from the default branch. **Update chart** refreshes it independently. If a refresh fails, the app shows the error and uses the last valid saved chart or its bundled chart. At the car, open the installer and select the saved version. **Check compatibility** and installation use files on the laptop and the wired ENET connection. The report identifies the selected release.

## First firmware validation

Use **Check compatibility** on a parked GR Supra with NBTevo_T24081I and a 1280 × 480 display. Save the compatibility report with both SHA-256 values, the exact SupraLink build tested, model year and market. The iDriveDeck result identifies the framework pair. The SupraLink status records in-car validation separately.

After installation and a parked restart, verify dashboard launch, both display modes, iDrive controller navigation, and live telemetry. Use **Find matching reports** to add the build, date, readings and limitations to the existing firmware issue. **Prepare GitHub report** opens the required fields for review when both hashes are available. Submit from your GitHub account. Record checks that could not be completed as pending.

A known label with a different pair requires a second capture. A new label with a known pair can be reviewed as an alias. For an unknown pair, compare newer iDriveDeck profiles first, then check the dashboard’s framework dependencies before scheduling a parked test. A maintainer can record the result in `installer/compatibility-registry.json` with the firmware, display, exact `release`, full `app` and `core` hashes, status, feature results in `features`, and an evidence link. Supply `--release TAG` to the packager for tagged builds. Local packages identify the embedded payload by digest.

## Connecting to the Supra

1. Open **SupraLink Installer** from Start. Select the saved release.
   To check before going to the car, open **Connection settings → Check this PC for a saved key**. This reads the local agent’s key availability. The head unit determines whether a key is authorized when you connect.
2. Park the car, wake iDrive, connect over wired ENET, and use the same authorized service connection you used for the original ID6Apps installation.
3. Choose **Check compatibility** and verify the head-unit fingerprint. The installer tries the existing service connection and keys available to the Windows OpenSSH agent. If the head unit accepts one, the check proceeds automatically. If it requires another credential, the installer then offers a service password field. An earlier installation by itself does not enroll a key on the car. Check the reported firmware, display and diagnostic gateway.
4. Choose **Install SupraLink** and confirm. Enter the head-unit service password or leave the field empty to use your authorized key. The dialog shows staging, backup, publication and file verification. Keep iDrive awake through verification. Save the backup path shown on success.
5. While parked, hold the volume knob until the display goes dark (about 30–45 seconds), then release it. If the display stays off, press the volume/power knob once. Watch for the Supra startup animation. When the menu returns, open **My Vehicle → SupraLink**. Check the live readings. AFR uses BoostDeck’s measured-lambda signal. Each tire reports its own pressure and temperature. Compare each corner with the factory tire screen once it has readings.

Turn the iDrive knob or tap a footer icon to change pages. Oil pressure appears below AFR on Home. G-meter shows live oil pressure and RPM and records the minimum PSI and corresponding RPM from the last sustained turn. Tap a temperature tile to change its units. The blue bar displays the driver’s accelerator percentage. The red bar displays the numeric brake-contact percentage reported by CDS. Both update in the head unit. While parked, press and release each pedal separately and check its bar. A valid zero shows 0%. Missing or out-of-range readings show a dash.

Under **Options → Tire temperature**, set where Warm and Hot begin for all four wheels. The upper range starts exactly at its cutoff. Upgrades use the warm and hot starts from your previous tire selection. A fresh installation starts at 95°F and 140°F. These are editable display preferences for the wheel sensors.

Under **Options → Tire pressure**, select **Cold** or **Warmed up**, then set front and rear low/high limits in PSI. The head unit remembers each context separately. Pressure coloring starts **Off**. Either axle can stay unset. Both endpoints are in range. Blue means below range, green means in range, and red means above range.

Rotate the controller to select a field and press to edit. Turn it to adjust by 1°F or 0.1 PSI per step, then press to save that field. Back discards the current adjustment.

The dashboard prefers HSFZ. Repeated connection or read failures switch engine gauges to MOST. The collector periodically retries HSFZ and returns when it recovers. A separate factory Vehicle reader supplies available tire pressures and temperatures while HSFZ readings are stale. The pedal bars use local CDS.

The simulated transport tests exercised fallback and recovery. Vehicle behavior on T24081I still needs a parked check.

Check **Options → SupraLink on full screen**. Uncheck it or press iDrive **Back** to return to the standard dashboard. Both views share the selected page, preferences and diagnostic worker. Full-screen display and controller behavior on T24081I require a parked hardware check.

Display layout measurements by [Andreas Boehm](https://github.com/AndreasBoehm/idrive6-layout-preview).
