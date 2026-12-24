# Installing SupraLink

This guide explains how to install, open and remove **SupraLink**. Read it once at home before you go to the car.

> [!WARNING]
> SupraLink changes the software of your head unit. Do everything in this guide while parked, and do not switch off the car or iDrive while an installation is running. You use SupraLink at your own risk: see the [MIT license](../LICENSE).

**Contents**

- [Before you start](#before-you-start)
- [Install with the Windows installer](#install-with-the-windows-installer)
- [Install with NBTApps](#install-with-nbtapps)
- [Check that it works](#check-that-it-works)
- [Updating](#updating)
- [Removing SupraLink](#removing-supralink)
- [Going back to the previous version](#going-back-to-the-previous-version)
- [Troubleshooting](#troubleshooting)
- [Reporting a problem](#reporting-a-problem)

## Before you start

Check these points first:

- [ ] Your car is a Toyota GR Supra with the NBT Evo iDrive 6 head unit and the **1280 × 480** display. The dashboard layout requires this display size.
- [ ] You know your iDrive software version, the full code that starts with `NBTevo_`. **NBTevo_T24081I** is the tested version. Both installers accept other ID6 versions with the same display size. Compatibility still needs verification.
- [ ] You can stay parked for about half an hour with the ignition on and iDrive awake. A long session drains the battery, so connect a battery charger if you have one.
- [ ] You have chosen how to install. The table below helps.
- [ ] If you installed a SupraLink release up to **v0.1.0-beta.6**, it sits in BoostDeck's folder. Use the Windows installer to migrate it. NBTApps refuses installation while the older copy occupies BoostDeck’s folder.

| | NBTApps | Windows installer |
| --- | --- | --- |
| **You need** | An Android 13 phone or newer with the NBTApps app, and the NBTApps Agent 1.6.0 or later on the head unit | A Windows PC (x64 or ARM64), an ENET cable, [Bavarian SSH Client](https://ssh.bavarian-aa.uk/) and an authorized head-unit password or SSH key |
| **Connection** | Wireless | ENET cable to the car's OBD port |
| **Compatibility report** | No. The package only checks the display size and looks for an older SupraLink. | Yes, with the firmware, display and framework fingerprints |
| **Updates and removal** | In the NBTApps app | Updates with the installer. Removal by hand, see below. |
| **Available** | Check the community catalogue for availability | [GitHub Releases](https://github.com/kchan438/supralink/releases) |

Use one way for a car and stay with it. The Windows installer refuses to change a SupraLink that NBTApps installed.

## Install with the Windows installer

### What you need

- A Windows PC with an x64 or ARM64 processor. The installer uses the Microsoft Edge WebView2 Runtime, which most Windows PCs already have.
- An ENET cable, OBD-II to Ethernet, and an Ethernet port or USB Ethernet adapter on the PC.
- **[Bavarian SSH Client for Windows](https://ssh.bavarian-aa.uk/)**. Download it separately. SupraLink Installer cannot enable SSH on the head unit.
- **An authorized head-unit service password or SSH key** to sign in once SSH is enabled. If you use a key, load it into the Windows OpenSSH agent before you leave.
- Internet access at home, once, to download a release.

### 1. Prepare at home

**Update the installer before installing a dashboard with swipe navigation.** Older installers omit the required `SupraLink_ALL_Widgets.zip` file. Use the matching setup EXE or portable ZIP, including when upgrading from beta.5 or earlier.

1. Open [Releases](https://github.com/kchan438/supralink/releases) and download **SupraLink-*version*-Setup-Windows.exe** for the version you want.
2. Run it once. It adds **SupraLink Installer** to the Start menu. For a portable install, extract the entire **SupraLink-*version*-T24081I-Installer-Windows.zip** instead and run **Open SupraLink Installer.cmd** inside its versioned folder. If the app asks for WebView2, install the [Microsoft Edge WebView2 Evergreen Runtime](https://developer.microsoft.com/microsoft-edge/webview2/) and open the app again.
3. Open **SupraLink Installer** while the laptop is online. By default it downloads and selects the highest numbered eligible release, including betas. **Get newest release** selects that version again. The installer verifies the ZIP against GitHub’s SHA-256 digest and refreshes its firmware compatibility chart. **Saved release file** shows the path in Downloads or, if that folder is unavailable, the installer cache. Public downloads require no GitHub account.
4. Download [Bavarian SSH Client for Windows](https://ssh.bavarian-aa.uk/) to the same laptop.

To choose another version, select **Refresh releases**, pick a release and choose **Download for offline use**. **Download again** verifies the saved copy and reuses it if intact. Saved releases and the bundled dashboard stay selectable offline.

A locally built installer without a release number starts with its bundled test dashboard selected. A release installer keeps a local ZIP selected when it is the preferred saved build. In both cases the online startup check refreshes the list without switching builds. Choose **Get newest release** to switch to the published dashboard.

To test your own dashboard, run `tools/build-native.sh` and then `python3 tools/package-dashboard.py`. Choose **Add local build…** and select the resulting ZIP. Local builds appear above online releases. The installer checks the layout and manifest and compares both native files with the SHA-256 hashes recorded by the build. These checks catch mixed files but do not authenticate the ZIP. Only import builds you trust. Older local ZIPs without hashes need rebuilding unless both binaries match the installer’s bundled build or the original supported pair.

At the car, the installer works from the files on the laptop and needs no internet. Wait for the startup check to finish. On narrow windows, choose **2. Vehicle** to continue.

### 2. Connect at the car

1. Park, switch the ignition on and wake iDrive.
2. Connect the ENET cable between the car's OBD port and the laptop.
3. Open **Bavarian SSH Client**. Leave **SSH IP** blank for automatic discovery, choose **Enable SSH** and wait for confirmation. The **Install** button in this client is for the NBTApps Agent.
4. Switch to **SupraLink Installer** and select the release you saved.

Temporary SSH ends when iDrive restarts. If it restarts before you finish, use **Enable SSH** again before repeating the compatibility check. You can open the installed dashboard without SSH.

Leave **Connection settings** blank for automatic discovery. If you know the diagnostic gateway IP, you can enter it there. When neither your entry nor discovery supplies an address, the installer checks `169.254.21.3` and warns before writing that default. A failed wired gateway check still blocks installation.

### 3. Check compatibility

1. Choose **Check compatibility**.
2. The first time, the installer shows the head unit's SSH fingerprint. Verify the fingerprint against a trusted record for your head unit before accepting it.
3. If the head unit does not accept a key from this PC, enter the head-unit service password when prompted.
4. If the installer asks for a firmware version, enter the full `NBTevo_` code shown in iDrive. If it asks for a display resolution, choose 1280 × 480 only if you know your display has it, then check again.
5. Read the result. Open **Compatibility report** for framework hashes and reporting links. Choose **Close** or press Esc to return.

| Result | What to do |
| --- | --- |
| The check passes and **Install SupraLink** is available | Continue below. On firmware other than NBTevo_T24081I, the installer reminds you that SupraLink is untested there. Save the report so you can share your result. |
| The display is not 1280 × 480 | Stop here and keep your current setup. SupraLink is laid out for 1280 × 480 only. |
| The framework fingerprints differ from the expected pair | SupraLink still installs. If it happens again, report both hashes with the release, model year and market. |
| The framework pair is unknown | SupraLink still installs. Use **Find matching reports**. With both hashes available, **Prepare GitHub report** opens a report for you to review and submit. |
| The connection, sign-in or gateway check fails | See [Troubleshooting](#troubleshooting). Compatibility is still unknown, so do not install yet. |

### 4. Install

1. Choose **Install SupraLink** and verify the dashboard name before confirming. If you change builds, check compatibility again.
2. Enter the head-unit service password again, or leave the field empty to use the key accepted during the compatibility check. **Connection settings → Check this PC for a saved key** shows whether the PC has a key available.
3. Watch the steps: staging, backup, publishing and file verification. Keep iDrive awake until the installer reports success.
4. After the installer verifies the dashboard files on the head unit, a green check appears beside **SupraLink installed**. Choose **Copy** to save the backup path, for example `/var/opt/hmi/data/ID5/GaugeDeck-…`. Choose **Done** or **×** to close the dialog. **Restart instructions** reopens it until you start another check or change the selection.

The installer copies the dashboard into `/var/opt/hmi/data/ID5/Plugins/SupraLink`. Besides that folder it only creates the backup folder and, if you come from v0.1.0-beta.6 or older, moves the old copy out of BoostDeck's folder into that backup. If publishing fails, the installer attempts to restore the previous state. If it reports that rollback needs inspection, save the error and backup path and stop before retrying.

**Installation failed** means the installer detected an error, such as a file that did not match the staged copy. **Installation unconfirmed** means the installer lost the final result or could not verify the published files. SupraLink may already be installed. Check the head unit before trying again.

In either case, choose **Copy error** to save the complete message, including any transaction folder path. You can reopen **Error details** from the vehicle panel until you start another check or change the selection.

### 5. Restart iDrive

1. Hold the volume knob until the screen goes dark, about 30 to 45 seconds, then release it.
2. Press the volume knob once, then wait for the animated Supra logo.
3. When the iDrive menu returns, open **My Vehicle → SupraLink**.

Then [check that it works](#check-that-it-works).

## Install with NBTApps

> [!NOTE]
> If SupraLink is unavailable in the NBTApps catalogue, use the Windows installer for a new installation.

[NBTApps](https://github.com/tom-pryor/nbtapps) is an app store for NBT Evo head units. It installs signed packages from an Android phone, without a cable.

### What you need

- An Android 13 phone or newer with the NBTApps app from [nbtapps.com](https://nbtapps.com/download/).
- The **NBTApps Agent 1.6.0 or later** on the head unit. It is installed once. NBTApps' [Agent guide](https://github.com/tom-pryor/nbtapps/blob/main/headunit/INSTALL.md) explains how, starting from a root shell on the head unit.

### Steps

1. Set up the Agent and pair your phone: connect the phone to the car and enter the code the head unit shows.
2. In NBTApps, open SupraLink among the community packages. Verify the package version before installing.
3. Choose install. Before anything is copied, the package checks that the head unit reports a 1280 × 480 display and that no older SupraLink sits in BoostDeck's folder.
4. NBTApps copies the dashboard into `/var/opt/hmi/data/ID5/Plugins/SupraLink`, and iDrive restarts.

Then [check that it works](#check-that-it-works).

## Check that it works

Do these checks while still parked:

1. Open **My Vehicle → SupraLink**.
2. Turn the controller through Home, Oil & Cooling, Intake & Fuel, Ignition and G Meter. Tap a footer icon and try swiping left and right across the gauges. Swipes stop at the first and last visible tabs. **Back** returns to My Vehicle.
3. Live values appear within a few seconds. Compare each tire with the factory tire screen once that has readings.
4. Press the accelerator and the brake one at a time. Check the two bars on Home. A valid zero shows 0%. Missing or out-of-range readings show a dash.
5. Press **OPTION** and open a few settings. Try **SupraLink on full screen**, reopen the dashboard and check navigation in both views. Under **Developers options**, enable **Show head unit stats**. Check the extra tab after G Meter. Disabling the option on that page should return you to G Meter.
6. If you use BoostDeck or other iDriveDeck apps, check that they still open.

If something does not work, see [Troubleshooting](#troubleshooting). If it works on firmware other than T24081I, please [tell us](https://github.com/kchan438/supralink/issues) so others know.

## Updating

**Windows installer.** Update the installer and download the new dashboard release at home as in [step 1](#1-prepare-at-home). At the car, [connect over ENET and enable SSH with Bavarian SSH Client](#2-connect-at-the-car). In **SupraLink Installer**, run **Check compatibility** and **Install SupraLink** again, then restart iDrive. The installer carries all SupraLink settings over: units, colors, peak markers, warning limits, tire profiles, shift points and the developer settings. The replaced version goes into a new backup folder.

**NBTApps.** Update SupraLink in the NBTApps app. Your settings stay.

**From v0.1.0-beta.6 or older.** These releases used BoostDeck's folder and replaced BoostDeck. The Windows installer moves such a copy into its backup, keeps its settings and installs SupraLink into its own folder. To restore BoostDeck, reinstall it separately with the iDriveDeck installer.

## Removing SupraLink

**Installed with NBTApps.** Remove SupraLink in the NBTApps app. This also deletes its settings.

**Installed with the Windows installer.** Use a Windows installer that includes **Uninstall SupraLink**. You can remove the dashboard without downloading a release or checking the diagnostic gateway. These steps still need validation on a parked T24081I.

1. Park, wake iDrive and [connect over ENET and enable SSH with Bavarian SSH Client](#2-connect-at-the-car).
2. Under **Vehicle connection**, choose **Uninstall SupraLink**. Confirm the head unit and sign in if prompted. This first check makes no changes.
3. Review the detected version and folder. Some builds show an unknown version, and beta.3 and beta.4 share the same plugin. If the installer finds a legacy copy in BoostDeck's folder, removing it leaves that slot empty. Reinstall BoostDeck separately if you want it back.
4. Leave **Restore settings on the next Windows install** checked to reuse your preferences, or clear it to start with defaults. Either way the complete backup on the head unit includes the original settings. Cancel to leave the installation unchanged.
5. Confirm **Uninstall SupraLink** and sign in again if prompted. Save the backup path. The installer moves the folder to `old-SupraLink` (or `old-BoostDeck` for a legacy copy) inside that folder and checks the backup and active plugin path.
6. [Restart iDrive](#5-restart-idrive). Check that **My Vehicle** no longer lists SupraLink and that your other apps still open.

The installer stops if it cannot identify the dashboard safely or finds both copies. If a move or settings copy fails, it attempts to restore the previous installation. If removal is unconfirmed, the lock remains or rollback needs inspection, save the error and transaction path. Check the head unit before retrying. Keep the backup until you have verified iDrive.

## Going back to the previous version

An in-place Windows upgrade backs up the previous standalone SupraLink folder as `old-SupraLink`. Use the backup path you wrote down. Only do this if you are comfortable with a shell on the head unit.

1. [Connect over ENET and enable SSH with Bavarian SSH Client](#2-connect-at-the-car), then sign in to the head unit with your SSH terminal.
2. Verify that the backup contains `old-SupraLink/SupraLink.manifest` and that `SupraLink-newer` does not already exist. Replace `GaugeDeck-…` with your actual backup folder name. Stop on any error.

   ```sh
   cd /var/opt/hmi/data/ID5 &&
   test -f GaugeDeck-…/old-SupraLink/SupraLink.manifest &&
   test ! -e SupraLink-newer &&
   mv Plugins/SupraLink SupraLink-newer &&
   mv GaugeDeck-…/old-SupraLink Plugins/SupraLink
   ```

3. If the second move fails, restore `SupraLink-newer` to the vacant `Plugins/SupraLink` path before restarting. After a successful restore, restart iDrive as in [step 5](#5-restart-idrive).

A first installation or migration from BoostDeck’s folder may have no `old-SupraLink`. In that case these rollback steps do not apply.

## ENET readings

Leave **Diagnostic connection** on **Auto** for normal use. It tries MOST first. If Ethernet is needed, SupraLink tries the saved address or the default and searches automatically if that fails. This also works without a saved address on a fresh NBTApps install. No file editing is required.

If a warning appears, check the ENET connection while parked. If your adapter needs USB power, make sure it is powered. The dashboard notice disappears after five seconds, even if ENET stays offline. SupraLink keeps retrying silently. Switching to **MOST only** clears the notice immediately and stops ENET searches.

To see the connection hint or retry immediately, choose **Options → Developers options → Search for gateway**. This checks for an Ethernet gateway without changing modes. **MOST only** keeps Ethernet off. If multiple gateways reply, SupraLink waits for a single result. Check for other connected networks and try again.

Discovery needs an active Ethernet route. It cannot power up a disconnected link. The discovered address is temporary and the original settings are preserved. Head-unit discovery still needs vehicle confirmation.

## Troubleshooting

| What you see | What to do |
| --- | --- |
| *No 169.254.x.x network adapter found* | Check the ENET cable and adapter. Wake iDrive, wait until Windows shows the Ethernet connection, then try again. |
| Bavarian SSH Client cannot find the car | Check the ENET cable and wake iDrive. Temporarily disconnect Wi-Fi and other networks, leave **SSH IP** blank and try **Enable SSH** again. |
| *No head unit with SSH enabled answered over wired ENET* | Wait for **Bavarian SSH Client** to confirm **Enable SSH**, then retry **Check compatibility** in SupraLink Installer. If discovery still fails, enter the known head unit IP under **Connection settings**. |
| *SSH could not connect … Check that temporary SSH access is enabled* | If iDrive restarted, choose **Enable SSH** again in **Bavarian SSH Client**. Check the head-unit address and sign-in details before retrying. |
| *The head unit did not accept an SSH key from this PC* | Enter the head unit password when the installer asks for it. |
| *Could not reach the diagnostic gateway on port 6801* | Check the gateway address under **Connection settings**. The usual address is `169.254.21.3`. |
| *SupraLink was installed with NBTApps* | Update or remove SupraLink in the NBTApps app. |
| *The install lock already exists* | An earlier installation was interrupted or is still running. Close any other installer window and try again. If the message stays, [report it](#reporting-a-problem) with the full text and do not remove files by hand. |
| SupraLink is missing after installing | Restart iDrive fully as in [step 5](#5-restart-idrive). |
| Readings stay at `--` | A dash for a few seconds after opening a page is normal. If readings stay blank, set **Options → Developers options → Diagnostic connection** to **Auto**. With **Show head unit stats** on, the Network card shows which route SupraLink uses. |
| Readings go STALE or blank for a moment on MOST | Known issue, tracked in [#41](https://github.com/kchan438/supralink/issues/41). |
| Swiping the dashboard does not change pages | Use the controller or footer icons. For a Windows install, update the installer to the matching version and reinstall the dashboard. The updated installer can recover the gesture widget from the saved release ZIP. Download the release again if that ZIP is missing. |
| iDrive does not start properly after installing | Restart iDrive once more as in [step 5](#5-restart-idrive). If it still does not start properly, follow the steps to [remove SupraLink](#removing-supralink) or [go back to the previous version](#going-back-to-the-previous-version), and report it. |

## Reporting a problem

Open an [issue](https://github.com/kchan438/supralink/issues) and include:

- The SupraLink release and how you installed it, NBTApps or the Windows installer
- Your iDrive software version (`NBTevo_…`), model year and market
- What you did, what you expected and what you saw, with a photo of the screen if you can
- From the Windows installer: the compatibility report with both SHA-256 values, and the backup path

Leave out passwords, keys and anything else that identifies your car or you.
