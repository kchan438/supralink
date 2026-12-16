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
3. Open **SupraLink Installer** and choose **Refresh releases**. Select a version and choose **Download for offline use**. Public releases download without a GitHub account. The installer checks the file against the SHA-256 digest GitHub publishes and refreshes its firmware compatibility chart at the same time. **Saved release file** shows where the download went.
4. Download [Bavarian SSH Client for Windows](https://ssh.bavarian-aa.uk/) to the same laptop.

At the car, the installer works from the files on the laptop and needs no internet.

### 2. Connect at the car

1. Park, switch the ignition on and wake iDrive.
2. Connect the ENET cable between the car's OBD port and the laptop.
3. Open **Bavarian SSH Client**. Leave **SSH IP** blank for automatic discovery, choose **Enable SSH** and wait for confirmation. The **Install** button in this client is for the NBTApps Agent.
4. Switch to **SupraLink Installer** and select the release you saved.

Temporary SSH ends when iDrive restarts. If it restarts before you finish, use **Enable SSH** again before repeating the compatibility check. You can open the installed dashboard without SSH.

Leave **Connection settings** as they are. The installer finds the head unit on the ENET network by itself and uses `169.254.21.3` as the diagnostic gateway. Enter addresses there only if discovery fails and you know the right ones.

### 3. Check compatibility

1. Choose **Check compatibility**.
2. The first time, the installer shows the head unit's SSH fingerprint. Verify the fingerprint against a trusted record for your head unit before accepting it.
3. If the head unit does not accept a key from this PC, enter the head-unit service password when prompted.
4. If the installer asks for a firmware version, enter the full `NBTevo_` code shown in iDrive. If it asks for a display resolution, choose 1280 × 480 only if you know your display has it, then check again.
5. Read the result.

| Result | What to do |
| --- | --- |
| The check passes and **Install SupraLink** is available | Continue below. On firmware other than NBTevo_T24081I, the installer reminds you that SupraLink is untested there. Save the report so you can share your result. |
| The display is not 1280 × 480 | Stop here and keep your current setup. SupraLink is laid out for 1280 × 480 only. |
| The framework fingerprints differ from the expected pair | SupraLink still installs. If it happens again, report both hashes with the release, model year and market. |
| The framework pair is unknown | SupraLink still installs. Use **Find matching reports**. With both hashes available, **Prepare GitHub report** opens a report for you to review and submit. |
| The connection, sign-in or gateway check fails | See [Troubleshooting](#troubleshooting). Compatibility is still unknown, so do not install yet. |

### 4. Install

1. Choose **Install SupraLink** and confirm.
2. Enter the head-unit service password again, or leave the field empty to use the key accepted during the compatibility check. **Connection settings → Check this PC for a saved key** shows whether the PC has a key available.
3. Watch the steps: staging, backup, publishing and file verification. Keep iDrive awake until the installer reports success.
4. **Write down the backup path** shown at the end, for example `/var/opt/hmi/data/ID5/GaugeDeck-…`. It holds the version that was replaced and is your way back.

The installer copies the dashboard into `/var/opt/hmi/data/ID5/Plugins/SupraLink`. Besides that folder it only creates the backup folder and, if you come from v0.1.0-beta.6 or older, moves the old copy out of BoostDeck's folder into that backup. If publishing fails, the installer attempts to restore the previous state. If it reports that rollback needs inspection, save the error and backup path and stop before retrying.

### 5. Restart iDrive

1. Hold the volume knob until the screen goes dark, about 30 to 45 seconds, then release it.
2. If the screen stays dark, press the volume knob once.
3. Wait for the Supra startup animation and the iDrive menu.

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

**Installed with the Windows installer.** The installer has no remove option for SupraLink yet. The manual removal and rollback steps below follow the installer’s directory layout. They still need verification on a parked T24081I. Only proceed with authorized SSH access and a known recovery method.

1. [Connect over ENET and enable SSH with Bavarian SSH Client](#2-connect-at-the-car), then sign in to the head unit with your SSH terminal.
2. Confirm that `SupraLink-removed` does not already exist under `/var/opt/hmi/data/ID5`. Move SupraLink out of the Plugins folder. Stop if the move fails.

   ```sh
   mv /var/opt/hmi/data/ID5/Plugins/SupraLink /var/opt/hmi/data/ID5/SupraLink-removed
   ```

3. Restart iDrive as in [step 5](#5-restart-idrive). SupraLink is gone from My Vehicle.

Moving the folder keeps it, settings included, so you can put it back later with the reverse `mv`. Keep the folder until you have checked iDrive and the other apps.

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
