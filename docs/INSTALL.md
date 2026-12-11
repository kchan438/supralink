# Installing SupraLink

This guide takes you from a Supra without SupraLink to **Sport displays+** on the iDrive screen, and back again if you need to. Read it once at home before you go to the car.

> [!WARNING]
> SupraLink changes the software of your head unit. Do everything in this guide while parked, and do not switch off the car or iDrive while an installation is running. You use SupraLink at your own risk: see the [MIT license](../LICENSE).

**Contents**

- [Before you start](#before-you-start)
- [Install with the Windows installer](#install-with-the-windows-installer)
- [Install from a Mac](#install-from-a-mac)
- [Install with NBTApps](#install-with-nbtapps)
- [Check that it works](#check-that-it-works)
- [Updating](#updating)
- [Removing SupraLink](#removing-supralink)
- [Going back to the previous version](#going-back-to-the-previous-version)
- [Troubleshooting](#troubleshooting)
- [Reporting a problem](#reporting-a-problem)

## Before you start

Check these points first:

- [ ] Your car is a Toyota GR Supra with the NBT Evo iDrive 6 head unit and the **1280 × 480** display. SupraLink does not install on any other display size.
- [ ] You know your iDrive software version, the full code that starts with `NBTevo_`. **NBTevo_T24081I** is the tested version. Other iDrive 6 versions install, but nobody has tried them yet.
- [ ] You can stay parked for about half an hour with the ignition on and iDrive awake. A long session drains the battery, so connect a battery charger if you have one.
- [ ] You have chosen how to install. The table below helps.
- [ ] If you installed a SupraLink release up to **v0.1.0-beta.6**, it sits in BoostDeck's folder. Use the Windows installer once to move it; the NBTApps package refuses to install until then.

| | NBTApps | Windows installer | Mac installer |
| --- | --- | --- | --- |
| **You need** | An Android 13 phone or newer with the NBTApps app, and the NBTApps Agent 1.6.0 or later on the head unit | A Windows PC (x64 or ARM64), an ENET cable and temporary SSH access to the head unit | A Mac with Apple silicon or Intel, an ENET cable, a USB-C Ethernet adapter and temporary SSH access to the head unit |
| **Connection** | Wireless | ENET cable to the car's OBD port | ENET cable to the car's OBD port |
| **Compatibility report** | No. The package only checks the display size and looks for an older SupraLink. | Yes, with the firmware, display and framework fingerprints | Yes, the same as on Windows |
| **Updates and removal** | In the NBTApps app | Updates with the installer. Removal by hand, see below. | As with the Windows installer |
| **Available** | Submitted to the NBTApps catalogue as a pre-release and waiting for review | [GitHub Releases](https://github.com/kchan438/supralink/releases) | New. In releases that list **SupraLink-*version*-T24081I-Installer-macOS.zip** |

Use one way for a car and stay with it. The Windows and Mac installers refuse to change a SupraLink that NBTApps installed.

## Install with the Windows installer

### What you need

- A Windows PC with an x64 or ARM64 processor. The installer uses the Microsoft Edge WebView2 Runtime, which most Windows PCs already have.
- An ENET cable, OBD-II to Ethernet, and an Ethernet port or USB Ethernet adapter on the PC.
- **Temporary SSH access** to the head unit. The installer signs in to the head unit over SSH, but it does not switch SSH on. Enable it the same way as for iDriveDeck, described in [Enable temporary SSH on NBT Evo](https://github.com/inotbarnacle/iDriveDeck/blob/main/Installer.md#enable-temporary-ssh-on-nbt-evo). Temporary SSH ends whenever the head unit restarts.
- Internet access at home, once, to download a release.

### 1. Prepare at home

1. Open [Releases](https://github.com/kchan438/supralink/releases) and download **SupraLink-*version*-Setup-Windows.exe** from the newest release.
2. Run it once. It adds **SupraLink Installer** to the Start menu. If the app asks for WebView2, install the [Microsoft Edge WebView2 Evergreen Runtime](https://developer.microsoft.com/microsoft-edge/webview2/) and open the app again.
3. Open **SupraLink Installer** and choose **Refresh releases**. Select a version and choose **Download for offline use**. Public releases download without a GitHub account. The installer checks the file against the SHA-256 digest GitHub publishes and refreshes its firmware compatibility chart at the same time. **Saved release file** shows where the download went.

At the car, the installer works from the files on the laptop and needs no internet.

### 2. Connect at the car

1. Park, switch the ignition on and wake iDrive.
2. Connect the ENET cable between the car's OBD port and the laptop.
3. Enable temporary SSH on the head unit.
4. Open **SupraLink Installer** and select the release you saved.

Leave **Connection settings** as they are. The installer finds the head unit on the ENET network by itself and uses `169.254.21.3` as the diagnostic gateway. Enter addresses there only if discovery fails and you know the right ones.

### 3. Check compatibility

1. Choose **Check compatibility**.
2. The first time, the installer shows the head unit's SSH fingerprint. Accept it when the laptop is connected directly to your car by cable.
3. If the installer asks for a firmware version, enter the full `NBTevo_` code shown in iDrive. If it asks for a display resolution, choose 1280 × 480 only if you know your display has it, then check again.
4. Read the result:

| Result | What to do |
| --- | --- |
| The check passes and **Install SupraLink** is available | Continue below. On firmware other than NBTevo_T24081I, the installer reminds you that SupraLink is untested there. Save the report so you can share your result. |
| The display is not 1280 × 480 | Stop here and keep your current setup. SupraLink is laid out for 1280 × 480 only. |
| The framework fingerprints differ from the expected pair | SupraLink still installs. If it happens again, report both hashes with the release, model year and market. |
| The framework pair is unknown | SupraLink still installs. Use **Find matching reports**. With both hashes available, **Prepare GitHub report** opens a report for you to review and submit. |
| The connection, sign-in or gateway check fails | See [Troubleshooting](#troubleshooting). Compatibility is still unknown, so do not install yet. |

### 4. Install

1. Choose **Install SupraLink** and confirm.
2. Enter the head unit password from your SSH tool, or leave the field empty to sign in with a key loaded in this PC's SSH agent. **Connection settings → Check this PC for a saved key** shows whether the PC has one.
3. Watch the steps: staging, backup, publishing and file verification. Keep iDrive awake until the installer reports success.
4. **Write down the backup path** shown at the end, for example `/var/opt/hmi/data/ID5/GaugeDeck-…`. It holds the version that was replaced and is your way back.

The installer copies the dashboard into `/var/opt/hmi/data/ID5/Plugins/SupraLink`. Besides that folder it only creates the backup folder and, if you come from v0.1.0-beta.6 or older, moves the old copy out of BoostDeck's folder into that backup. If something fails halfway, it puts the previous state back from the same backup.

### 5. Restart iDrive

1. Hold the volume knob until the screen goes dark, about 30 to 45 seconds, then release it.
2. If the screen stays dark, press the volume knob once.
3. Wait for the Supra startup animation and the iDrive menu.

Then [check that it works](#check-that-it-works).

## Install from a Mac

The Mac installer is the same program as the Windows installer. It runs the same compatibility check and installation, but opens in your web browser instead of its own window. Everything this guide says about the Windows installer, from updating to removing SupraLink and troubleshooting, applies to it as well.

> [!NOTE]
> The Mac installer is new. It passes the automated tests on macOS, but nobody has installed SupraLink in a car from a Mac yet. It comes with releases that list **SupraLink-*version*-T24081I-Installer-macOS.zip**.

### What you need on the Mac

- A Mac with Apple silicon or an Intel processor.
- An ENET cable, OBD-II to Ethernet, and a USB-C Ethernet adapter if your Mac has no Ethernet port. macOS gives the adapter a 169.254.x.x address by itself.
- **Temporary SSH access** to the head unit, enabled as described in the [Windows section](#what-you-need). The Bavarian SSH Client used there is also available for macOS.

### Prepare the Mac at home

1. Download **SupraLink-*version*-T24081I-Installer-macOS.zip** from [Releases](https://github.com/kchan438/supralink/releases) and double-click it to extract it.
2. macOS blocks programs from developers it cannot verify. Remove the download mark once: open Terminal, type `xattr -dr com.apple.quarantine ` with a space at the end, drag the extracted folder into the Terminal window and press Return.
3. Double-click **Open SupraLink Installer.command** in the folder. A Terminal window opens, and the installer appears in your browser. It brings the release of the ZIP along as **Bundled dashboard**, so it needs no internet at the car.

### At the car with the Mac

1. Park, switch the ignition on and wake iDrive. Connect the ENET cable between the car's OBD port and the Mac, and enable temporary SSH on the head unit.
2. Double-click **Open SupraLink Installer.command** and keep **Bundled dashboard** selected.
3. Continue with [3. Check compatibility](#3-check-compatibility), [4. Install](#4-install) and [5. Restart iDrive](#5-restart-idrive). **Check this PC for a saved key** checks the SSH agent of your Mac.
4. If macOS asks whether Terminal may find devices on your local network, choose **Allow** and check again. If you declined, turn on **Terminal** under **System Settings → Privacy & Security → Local Network**. If no head unit answers, turn Wi-Fi off and check again.
5. When you are done, close the browser tab and press Control-C in the Terminal window.

## Install with NBTApps

> [!NOTE]
> SupraLink has been submitted to the NBTApps catalogue as a pre-release and is waiting for review. Until it appears in the app, use the Windows installer.

[NBTApps](https://github.com/tom-pryor/nbtapps) is an app store for NBT Evo head units. It installs signed packages from an Android phone, without a cable.

### What you need

- An Android 13 phone or newer with the NBTApps app from [nbtapps.com](https://nbtapps.com/download/).
- The **NBTApps Agent 1.6.0 or later** on the head unit. It is installed once. NBTApps' [Agent guide](https://github.com/tom-pryor/nbtapps/blob/main/headunit/INSTALL.md) explains how, starting from a root shell on the head unit.

### Steps

1. Set up the Agent and pair your phone: connect the phone to the car and enter the code the head unit shows.
2. In NBTApps, open SupraLink among the community packages. It is listed as a pre-release.
3. Choose install. Before anything is copied, the package checks that the head unit reports a 1280 × 480 display and that no older SupraLink sits in BoostDeck's folder.
4. NBTApps copies the dashboard into `/var/opt/hmi/data/ID5/Plugins/SupraLink`, and iDrive restarts.

Then [check that it works](#check-that-it-works).

## Check that it works

Do these checks while still parked:

1. Open **My Vehicle → Sport displays+**. In v0.1.0-beta.7 and older, the entry is called **SupraLink**.
2. Turn the controller. The pages change in the order Home, Oil & Cooling, Intake, Cylinders and G Meter. **Back** returns to My Vehicle.
3. Live values appear within a few seconds. Compare each tire with the factory tire screen once that has readings.
4. Press the accelerator and the brake one at a time. Each moves its bar on Home, and each shows 0 % when released.
5. Press **OPTION** and open a few settings. Try **Sport displays+ on full screen**, open the dashboard again, then switch it back if you prefer the standard view.
6. If you use BoostDeck or other iDriveDeck apps, check that they still open.

If something does not work, see [Troubleshooting](#troubleshooting). If it works on firmware other than T24081I, please [tell us](https://github.com/kchan438/supralink/issues) so others know.

## Updating

**Windows installer.** Download the new release at home as in [step 1](#1-prepare-at-home). At the car, run **Check compatibility** and **Install SupraLink** again, then restart iDrive. The installer carries all SupraLink settings over: units, colors, peak markers, warning limits, tire profiles, shift points and the developer settings. The replaced version goes into a new backup folder.

**NBTApps.** Update SupraLink in the NBTApps app. Your settings stay.

**From v0.1.0-beta.6 or older.** These releases used BoostDeck's folder and replaced BoostDeck. The Windows installer moves such a copy into its backup, keeps its settings and installs SupraLink into its own folder. BoostDeck itself does not come back by this. Reinstall it with the [iDriveDeck installer](https://github.com/inotbarnacle/iDriveDeck) if you want it.

## Removing SupraLink

**Installed with NBTApps.** Remove SupraLink in the NBTApps app. This also deletes its settings.

**Installed with the Windows installer.** The installer has no remove option for SupraLink yet. Remove it by hand over SSH, the same way the installer moves a version aside:

1. Enable temporary SSH and sign in to the head unit.
2. Move the SupraLink folder out of the Plugins folder:

   ```sh
   mv /var/opt/hmi/data/ID5/Plugins/SupraLink /var/opt/hmi/data/ID5/SupraLink-removed
   ```

3. Restart iDrive as in [step 5](#5-restart-idrive). Sport displays+ is gone from My Vehicle.

Moving the folder keeps it, settings included, so you can put it back later with the reverse `mv`. Once you are sure, delete it with `rm -r /var/opt/hmi/data/ID5/SupraLink-removed`.

## Going back to the previous version

Each installation with the Windows installer keeps the version it replaced in its backup folder, in a subfolder called `old-SupraLink`. Use the backup path you wrote down. Only do this if you are comfortable with a shell on the head unit.

1. Enable temporary SSH and sign in to the head unit.
2. Move the current version aside and the previous one back. Replace `GaugeDeck-…` with the folder name from your backup path:

   ```sh
   cd /var/opt/hmi/data/ID5
   mv Plugins/SupraLink SupraLink-newer
   mv GaugeDeck-…/old-SupraLink Plugins/SupraLink
   ```

3. Restart iDrive as in [step 5](#5-restart-idrive).

If a backup folder has no `old-SupraLink`, that installation was the first one, and there is nothing to go back to. Remove SupraLink instead.

## Troubleshooting

| What you see | What to do |
| --- | --- |
| *No 169.254.x.x network adapter found* | Check the ENET cable and adapter. Wake iDrive, wait until Windows shows the Ethernet connection, then try again. |
| *No head unit with SSH enabled answered over wired ENET* | Temporary SSH is off or ended with the last restart. Enable it again. If it still fails, enter the head unit IP under **Connection settings**. |
| *SSH could not connect … Check that temporary SSH access is enabled* | As above. Temporary SSH ends every time the head unit restarts. |
| *The head unit did not accept an SSH key from this PC* | Enter the head unit password when the installer asks for it. |
| *Could not reach the diagnostic gateway on port 6801* | Check the gateway address under **Connection settings**. The usual address is `169.254.21.3`. |
| *SupraLink was installed with NBTApps* | Update or remove SupraLink in the NBTApps app. |
| *The install lock already exists* | An earlier installation was interrupted or is still running. Close any other installer window and try again. If the message stays, [report it](#reporting-a-problem) with the full text and do not remove files by hand. |
| Sport displays+ is missing after installing | Restart iDrive fully as in [step 5](#5-restart-idrive). In v0.1.0-beta.7 and older, look for **SupraLink** under My Vehicle. |
| Readings stay at `--` | A dash for a few seconds after opening a page is normal. If readings stay blank, set **Options → Developers options → Diagnostic connection** to **Auto**. With **Show head unit stats** on, the Network card shows which route SupraLink uses. |
| Readings go STALE or blank for a moment on MOST | Known issue, tracked in [#41](https://github.com/kchan438/supralink/issues/41). |
| Swiping the dashboard does not change pages | Known issue, tracked in [#25](https://github.com/kchan438/supralink/issues/25). Use the controller or the footer icons. |
| iDrive does not start properly after installing | Restart iDrive once more as in [step 5](#5-restart-idrive). If it still does not start properly, enable temporary SSH, [remove SupraLink](#removing-supralink) or [go back to the previous version](#going-back-to-the-previous-version), and report it. |

## Reporting a problem

Open an [issue](https://github.com/kchan438/supralink/issues) and include:

- The SupraLink release and how you installed it, NBTApps or the Windows installer
- Your iDrive software version (`NBTevo_…`), model year and market
- What you did, what you expected and what you saw, with a photo of the screen if you can
- From the Windows installer: the compatibility report with both SHA-256 values, and the backup path

Leave out passwords, keys and anything else that identifies your car or you.
