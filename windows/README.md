# SupraLink installer

Installs the five-page SupraLink dashboard on any NBT Evo iDrive 6 software with the 1280 × 480 panel. SupraLink is tested on NBTevo_T24081I. SupraLink has its own plugin folder, `SupraLink`, and connector 130, so BoostDeck and the other iDriveDeck apps stay installed beside it. If an earlier SupraLink release occupies the BoostDeck folder, the installer moves it into the transaction backup and carries its settings over. A stock BoostDeck in that folder is left alone. If SupraLink was installed with NBTApps, update or remove it in the NBTApps app instead.

## Prepare for an offline installation

Run the **SupraLink setup EXE for your release** (for example, `SupraLink-v0.1.0-beta.6-Setup-Windows.exe`) once on Windows x64 or ARM64. Setup adds **SupraLink Installer** to your Start menu. If the app asks for WebView2, install the [Microsoft Edge WebView2 Evergreen Runtime](https://developer.microsoft.com/microsoft-edge/webview2/), then reopen the app.

For the portable installer, extract the entire ZIP and double-click **Open SupraLink Installer.cmd** in its release-numbered folder. If you are upgrading from beta.5 or earlier, either run the new setup once or switch to the new portable launcher. Both recognize release-numbered ZIPs.

**Upgrading to swipe navigation** — Use the matching setup or portable installer before selecting the new dashboard. Older installers copy only five files and omit the gesture widget. The updated installer can recover the widget from a saved release ZIP. If that ZIP is missing, download the release again.

While the laptop has internet access, choose **Refresh releases**, select a version, then **Download for offline use**. Public releases download without a GitHub account or token. This saves the selected dashboard ZIP (or the original Windows installer ZIP for an older release), verifies its GitHub SHA-256 digest, and prepares its dashboard files. Expand **Saved release file** for the path.

Download [Bavarian SSH Client for Windows](https://ssh.bavarian-aa.uk/) separately to the same laptop. You need it to enable temporary SSH for installation and updates. Have your authorized head-unit service password or SSH key ready.

Downloading a release also refreshes the firmware compatibility chart from the default branch. **Update chart** refreshes it independently. If a refresh fails, the app shows the error and uses the last valid saved chart or its bundled chart. At the car, the installer uses the saved files and your wired ENET connection. The report identifies the selected release.

## Check compatibility before installing

1. Park the Supra, wake iDrive and connect the laptop to the car with the ENET cable.
2. In **Bavarian SSH Client**, leave **SSH IP** blank for automatic discovery. Choose **Enable SSH** and wait for confirmation. The **Install** button here is for the NBTApps Agent.
3. Switch to **SupraLink Installer** and select the saved release. **Connection settings → Check this PC for a saved key** checks the laptop. The head unit verifies the key when you connect.
4. Select **Check compatibility** and verify the head-unit fingerprint when prompted. If prompted for a password, enter the head-unit service password. If the installer asks for a firmware version, enter the full NBTevo code shown in iDrive. If it asks for a display resolution, select your known panel resolution and check again.
5. Review the result for the selected release. **NBTevo_T24081I with a 1280 × 480 display** is the confirmed Supra configuration. The installer requires the 1280 × 480 display and accepts any iDrive 6 software, so on other firmware SupraLink is untested. An iDriveDeck match means the two framework files on your head unit match a known reference. Other Supra firmware versions still need verification.

| Result | Next step |
| --- | --- |
| The check succeeds and **Install SupraLink** is available | Confirm the firmware and display. On firmware other than NBTevo_T24081I, save the report: SupraLink has not been tried there. Continue below when ready to install or update SupraLink. |
| The display is not 1280 × 480 | Keep your current setup. SupraLink is laid out for 1280 × 480 only. |
| The report shows framework hashes that differ from the expected pair | SupraLink still installs. If the mismatch repeats, report both hashes with the selected release, model year, and market. |
| The report shows an unknown framework pair | SupraLink still installs. Use **Find matching reports**. With both hashes available, **Prepare GitHub report** opens the details for you to review and submit. |
| Connection, authorization, or gateway check fails | If iDrive restarted, temporary SSH ended. Choose **Enable SSH** again in **Bavarian SSH Client** before retrying **Check compatibility**. If the problem persists, check the cable, addresses and credentials. |

## Install and verify while parked

1. Choose **Install SupraLink** and confirm. Enter the head-unit service password or leave the field empty to use your authorized key. The dialog shows staging, backup, publication and file verification. Keep iDrive awake through verification. Save the backup path shown on success.
2. While parked, hold the volume knob until the display goes dark (about 30–45 seconds), then release it. If the display stays off, press the volume/power knob once. Watch for the Supra startup animation. When the menu returns, open **My Vehicle → SupraLink**. Check the live readings. AFR uses BoostDeck’s measured-lambda signal. Each tire reports its own pressure and temperature. Compare each corner with the factory tire screen once it has readings.
3. Try the iDrive controller, switch between standard and fullscreen modes, and confirm live values appear. Keep the backup path and record the release you installed if you report a problem.

## Using the dashboard

Turn the iDrive knob or tap a footer icon to change pages. Oil pressure appears below AFR on Home. G-meter shows live oil pressure and RPM and records the minimum PSI and corresponding RPM from the last sustained turn. Tap a temperature tile to change its units. The blue bar displays the driver’s accelerator percentage. The red bar displays the numeric brake-contact percentage reported by CDS. Both update in the head unit. While parked, press and release each pedal separately and check its bar. A valid zero shows 0%. Missing or out-of-range readings show a dash.

Under **Options → Tire profile → Tire temperature**, set where Warm and Hot begin for all four wheels. The upper range starts exactly at its cutoff. Upgrades use the warm and hot starts from your previous tire selection. A fresh installation starts at 95°F and 140°F. These are editable display preferences for the wheel sensors.

Under **Options → Tire profile → Tire pressure**, select **Cold** or **Warmed up**, then set front and rear low/high limits in PSI. The head unit remembers each context separately. Pressure coloring starts **Off**. Either axle can stay unset. Both endpoints are in range. Blue means below range, green means in range, and red means above range.

Rotate the controller to select a field and press to edit. Turn it to adjust by 1°F or 0.1 PSI per step, then press to save that field. Back discards the current adjustment.

**Options → Developers options → Diagnostic connection** controls dashboard telemetry. Auto checks MOST first, uses ENET (HSFZ) when the tunnel is unavailable, and periodically checks for MOST recovery. MOST only and ENET only keep dashboard reads on the selected route. A separate factory Vehicle reader supplies available tire pressures and temperatures while HSFZ readings are stale. The pedal bars use local CDS.

The simulated transport tests exercised fallback and recovery. Vehicle behavior on T24081I still needs a parked check.

Check **Options → SupraLink on full screen**. Uncheck it to return to the standard dashboard. In either mode, swipe left or right across the gauges to move one page, or tap a footer icon to jump directly to a page. From the dashboard, iDrive **Back** returns to My Vehicle. Both views share the selected page, preferences and diagnostic worker. Full-screen display and controller behavior on T24081I require a parked hardware check.

## Recording firmware validation

Use **Check compatibility** on a parked GR Supra with a 1280 × 480 display. Save the compatibility report with both SHA-256 values, the exact SupraLink build tested, model year and market. The iDriveDeck result identifies the framework pair. The SupraLink status records in-car validation separately.

After installation and a parked restart, verify dashboard launch, both display modes, iDrive controller navigation, and live telemetry. Use **Find matching reports** to add the build, date, readings and limitations to the existing firmware issue. **Prepare GitHub report** opens the required fields for review when both hashes are available. Submit from your GitHub account. Record checks that could not be completed as pending.

A known label with a different pair requires a second capture. A new label with a known pair can be reviewed as an alias. For an unknown pair, compare newer iDriveDeck profiles first, then check the dashboard’s framework dependencies before scheduling a parked test. A maintainer can record the result in `installer/compatibility-registry.json` with the firmware, display, exact `release`, full `app` and `core` hashes, status, feature results in `features`, and an evidence link. Supply `--release TAG` to the packager for tagged builds. Local packages identify the embedded payload by digest.
