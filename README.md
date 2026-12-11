<div align="center">

<h1>SupraLink</h1>

<p><b>Live engine, oil, cooling, tire and g-force readings on the GR Supra's own iDrive screen.</b></p>

<img src="docs/screenshots/home-display.png" width="100%" alt="The SupraLink Home page on the Supra's 1280 × 480 iDrive display: a boost dial with its peak, accelerator and brake bars, AFR, oil pressure, intake and outside air, oil, coolant and gearbox temperatures with their zones, and pressure and temperature for all four tires">

<p>
<a href="https://github.com/kchan438/supralink/releases"><b>Download</b></a>
&nbsp;&nbsp;|&nbsp;&nbsp;
<a href="docs/INSTALL.md"><b>Installation guide</b></a>
&nbsp;&nbsp;|&nbsp;&nbsp;
<a href="#using-sport-displays">Using it</a>
&nbsp;&nbsp;|&nbsp;&nbsp;
<a href="https://github.com/kchan438/supralink/issues">Report a problem</a>
</p>

</div>

SupraLink adds **Sport displays+** to **My Vehicle** on the Toyota GR Supra's NBT Evo (iDrive 6) head unit. Its pages show what the engine computer, the tire sensors and the pedals report, drawn by the head unit itself. There is nothing to plug in while you drive, and no phone or tablet on the dash. SupraLink installs next to BoostDeck and the other iDriveDeck apps and leaves them as they are.

> [!WARNING]
> SupraLink is an experimental pre-release and still far from complete. It changes the software of your head unit. Install, configure and test it only while parked, and keep the backup path the Windows installer shows you. You use SupraLink at your own risk. It is provided as is, without warranty: see the [MIT license](LICENSE).

## Does it fit my car?

<table>
<tr><th align="left" valign="top" width="24%">Car</th><td valign="top">Toyota GR Supra (J29) with the NBT Evo iDrive 6 head unit</td></tr>
<tr><th align="left" valign="top" width="24%">Display</th><td valign="top">1280 × 480 only. Both installers refuse any other size.</td></tr>
<tr><th align="left" valign="top" width="24%">iDrive software</th><td valign="top">Tested on <b>NBTevo_T24081I</b>. Other iDrive 6 versions install, but nobody has tried them yet. Please <a href="https://github.com/kchan438/supralink/issues">tell us how it went</a>.</td></tr>
<tr><th align="left" valign="top" width="24%">Other apps</th><td valign="top">SupraLink has its own plugin folder, <code>SupraLink</code>, and its own connector, 130. BoostDeck and the other iDriveDeck apps stay installed beside it.</td></tr>
<tr><th align="left" valign="top" width="24%">State</th><td valign="top">Pre-release. v0.1.0-beta.7 ran all five pages with live readings on a parked T24081I Supra. See <a href="#project-status">Project status</a>.</td></tr>
</table>

## The pages

Home is the page at the top of this README. Turn the iDrive controller or tap an icon in the footer to reach the others.

<table>
<tr>
<td width="50%" valign="top">
<img src="docs/screenshots/oil-and-cooling.png" alt="Oil & Cooling: oil pressure, its margin above the calculated minimum, oil temperature and engine speed on the left; coolant, radiator, radiator fan request and turbo pump speed on the right">
<br><b>Oil & Cooling</b><br>
Oil pressure beside the minimum the engine needs at the current speed and oil temperature, plus oil temperature and RPM. On the right: coolant, radiator outlet, fan request and the turbo coolant pump. Each row keeps its peak of the drive.
</td>
<td width="50%" valign="top">
<img src="docs/screenshots/intake.png" alt="Intake: intake air at 148 °F against outside air at 72 °F, a difference of 76 °F and 14.2 PSI of manifold pressure">
<br><b>Intake</b><br>
Intake air against outside air on one scale, the difference between the two, and manifold pressure from vacuum to boost.
</td>
</tr>
<tr>
<td width="50%" valign="top">
<img src="docs/screenshots/ignition.png" alt="Cylinders: the ignition angle of each of the six cylinders, its deviation from the median of all six, and an engine timing card with median, spread and the three DME angles">
<br><b>Cylinders</b><br>
The ignition angle of each cylinder against the median of all six, so a single cylinder pulling timing stands out. The Engine timing card keeps the worst cylinder of the drive.
</td>
<td width="50%" valign="top">
<img src="docs/screenshots/g-meter.png" alt="G Meter: the live g-force dot over the area reached this drive, lateral, longitudinal and combined g with their drive peaks, and oil pressure in corners">
<br><b>G Meter</b><br>
Your live g-force over the area you have reached this drive, with lateral, braking, acceleration and combined peaks. Oil in corners shows the oil pressure and keeps the lowest reading of the last sustained turn.
</td>
</tr>
<tr>
<td width="50%" valign="top">
<img src="docs/screenshots/head-unit-stats.png" alt="Head unit stats: CPU, memory and uptime of the head unit, storage, network addresses and diagnostic route, and SupraLink's own CPU and memory use">
<br><b>Head unit stats</b>, optional<br>
CPU, memory, storage and network of the head unit, and what SupraLink itself uses. Off by default; switch it on under <b>Options → Developers options</b>.
</td>
<td width="50%" valign="top">
<br><b>How these were captured</b><br>
All screenshots show simulated readings. Oil & Cooling, Intake and Cylinders come from SupraLink's full-screen renderer. Home, G Meter and Head unit stats were captured in an iDrive 6 emulator.
</td>
</tr>
</table>

## Built for the drive

**Warnings that wait for you.** Readings turn amber or red at limits you choose. A short red event, such as one cylinder pulling timing for a moment, stays marked above its footer tab until you open that page. You can keep your eyes on the road and check afterwards. With **Flash for red alerts** the shift strip on Home flashes red as well.

**Numbers you can trust.** When a reading stops updating, SupraLink keeps the last value with a STALE tag and then shows `--`. A frozen number never pretends to be live. Engine readings come over the car's MOST diagnostic tunnel first. When that is unavailable, SupraLink switches to Ethernet (ENET) and returns to MOST once it recovers. Tire pressures and temperatures fall back to the factory tire data when diagnostic readings go quiet.

**The whole drive, not just this second.** The detail pages keep the peaks of the drive, and small pointers mark them on the bars. The boost dial keeps its peak, and the G meter keeps the area you have reached. **Options → Reset peak values** clears them all for the next session.

**Light on the head unit.** SupraLink only sends diagnostic *read* requests. It never codes, flashes or writes to a control unit. It reads what the open page shows, checks the warning values of the other pages in spare turns, and stops its diagnostic worker when the dashboard is hidden. The optional Head unit stats page shows what that costs.

## Install

There are three ways to install SupraLink. Pick one and stay with it: the Windows and Mac installers leave a copy that NBTApps installed alone.

| | NBTApps, from your phone | Windows installer, from a laptop | Mac installer, from a MacBook |
| --- | --- | --- | --- |
| **You need** | An Android 13 phone or newer with the [NBTApps](https://nbtapps.com) app, and the NBTApps Agent 1.6.0 or later on the head unit | A Windows PC (x64 or ARM64), an ENET cable and temporary SSH access to the head unit | A Mac with Apple silicon or Intel, an ENET cable, a USB-C Ethernet adapter and temporary SSH access |
| **Connection** | Wireless | ENET cable to the car's OBD port | ENET cable to the car's OBD port |
| **Updates** | In the NBTApps app | Install a newer release over the old one. Your settings carry over. | As on Windows |
| **Removing** | In the NBTApps app | Not in the installer yet. The guide shows how. | As on Windows |
| **Available** | Submitted to the NBTApps catalogue as a pre-release and waiting for review | [GitHub Releases](https://github.com/kchan438/supralink/releases) | New. In releases that list **SupraLink-*version*-T24081I-Installer-macOS.zip** |

**With the Windows installer**, in short:

1. At home, download **SupraLink-*version*-Setup-Windows.exe** from [Releases](https://github.com/kchan438/supralink/releases), run it, open **SupraLink Installer** and choose **Download for offline use**.
2. At the car, park, wake iDrive, connect the ENET cable and enable temporary SSH.
3. Choose **Check compatibility**, then **Install SupraLink**. Write down the backup path it shows.
4. Restart iDrive: hold the volume knob until the screen goes dark, about 30 to 45 seconds, then release it.
5. Open **My Vehicle → Sport displays+**.

**With the Mac installer**, the steps are the same. The installer opens in your web browser, and macOS needs one Terminal command before the first start. The guide's [Mac section](docs/INSTALL.md#install-from-a-mac) covers what differs.

**With NBTApps**, once SupraLink is listed: pair your phone with the head unit, install SupraLink from the community packages and wait for iDrive to restart.

**[Read the full installation guide](docs/INSTALL.md)** before you go to the car. It covers what to prepare, each compatibility result, updating from older releases, removing SupraLink, going back to the previous version and what to do when something fails.

## Using Sport displays+

Open **My Vehicle → Sport displays+**. In v0.1.0-beta.7 and older, the entry is called **SupraLink**.

- **Change pages:** turn the controller, or tap an icon in the footer.
- **Leave:** press **Back** to return to My Vehicle.
- **Settings:** press **OPTION** on the controller.
- **Quick taps:** tap the boost dial to clear the boost peak. Tap a temperature tile to switch its unit, or the tire panel to switch all four tire temperatures.

**Colors.** Blue is cold or below range, green is normal, amber is a caution and red is critical. A small bar above a footer icon means a warning occurred on that page since you last looked. An amber bar blinks while the condition lasts. A red bar blinks until you open the page.

**Options.** The settings are grouped by what they change. First how the dashboard looks, then the limits that decide when a reading warns, and the developer settings last. To edit a value, select it, turn the controller to change it and press to save. **Back** leaves the saved value as it was.

| Option | What it does | Default |
| --- | --- | --- |
| **Sport displays+ on full screen** | Opens the dashboard without the iDrive frame from the next launch on. | Off |
| **Units** | Imperial (°F, PSI) or Metric (°C, bar) for every reading. | Imperial |
| **Color coding → Colored values** | Colors readings by their warning limits. When off, the numbers are white, but bars and footer markers still warn. | On |
| **Color coding → Bar colors** | **All zones** lights the cold, normal and hot zones with a tick at the value. **Active zone** lights only the zone that holds the value. **Fill** fills the bar in the color of its zone. | All zones |
| **Peak markers** | A small pointer on each bar marks the peak of the drive. | On |
| **Reset peak values** | Clears the drive peaks, the boost peak, the G meter area and the footer markers. | |
| **Warning limits** | Where oil, coolant, gearbox and intake temperatures, the oil pressure margin and the ignition deviation turn amber or red. **Restore defaults** brings back the starting values. | Oil 125 °C, coolant 115 °C, gearbox 120 °C, intake 50 °C and 65.6 °C, margin 5 PSI, ignition 3° and 6° |
| **Tire profile** | **Tire temperature** sets where Warm and Hot begin. **Tire pressure** sets front and rear ranges for cold and for warmed-up tires. | Warm from 95 °F, hot from 140 °F, pressure colors off |
| **Shift lights → RPM shift lights** | Shows the twelve-segment shift strip across the top of Home. | On |
| **Shift lights → Shift points** | **Lights from**, **Red from** and **Flash from**, in steps of 100 RPM. | 4,500, 6,200 and 6,500 RPM |
| **Shift lights → Flash for red alerts** | Flashes the strip red while a reading is red. | Off |
| **Developers options → Diagnostic connection** | **Auto** reads over MOST and falls back to ENET. **MOST only** and **ENET only** keep one route. | Auto |
| **Developers options → Show STALE** | Tags a held reading STALE until it expires. | On |
| **Developers options → Show head unit stats** | Adds the Head unit stats page after G Meter. | Off |

SupraLink keeps these settings in its plugin folder. The Windows installer carries them over to a new release.

## Project status

<table>
<tr><th align="left" valign="top" width="24%">Tested in the car</th><td valign="top">v0.1.0-beta.7 on a parked T24081I Supra: all five pages, live readings over MOST and ENET, and installation with the Windows installer.</td></tr>
<tr><th align="left" valign="top" width="24%">Coming in the next release</th><td valign="top">The <b>Sport displays+</b> name, <b>Flash for red alerts</b>, the G meter reach area, shift points, grouped Options and the Head unit stats page. These pass the automated tests and were checked in an iDrive 6 emulator, but not yet in a car.</td></tr>
<tr><th align="left" valign="top" width="24%">Still to check in a car</th><td valign="top">Full-screen mode and the controller in it, a first installation through NBTApps and a first installation from a Mac.</td></tr>
<tr><th align="left" valign="top" width="24%">Known issues</th><td valign="top">Swiping the dashboard body does not change pages (<a href="https://github.com/kchan438/supralink/issues/25">#25</a>). Readings over MOST can go blank or STALE for a moment (<a href="https://github.com/kchan438/supralink/issues/41">#41</a>).</td></tr>
<tr><th align="left" valign="top" width="24%">Planned</th><td valign="top">An Intake & Fuel page (<a href="https://github.com/kchan438/supralink/issues/36">#36</a>), settings that survive reinstalls and a USB export (<a href="https://github.com/kchan438/supralink/issues/45">#45</a>), MHD+ map controls (<a href="https://github.com/kchan438/supralink/issues/33">#33</a>) and a plain-language developer guide (<a href="https://github.com/kchan438/supralink/issues/47">#47</a>).</td></tr>
</table>

Release notes for each version are on the [Releases](https://github.com/kchan438/supralink/releases) page.

## Questions

<details>
<summary><b>Does SupraLink replace BoostDeck?</b></summary>
<br>

No. Since v0.1.0-beta.7, SupraLink has its own folder and connector and installs beside BoostDeck. Releases up to v0.1.0-beta.6 used BoostDeck's folder. If you still have one of those, the Windows installer moves it into its backup and keeps your settings. Reinstall BoostDeck with the [iDriveDeck installer](https://github.com/inotbarnacle/iDriveDeck) if you want it back.
</details>

<details>
<summary><b>Can SupraLink harm my car?</b></summary>
<br>

SupraLink only reads from the car's control units and never writes to them. The risk is on the head unit: the plugin runs inside the program that draws iDrive, so a fault can keep iDrive from starting properly. The Windows installer works in a reversible transaction and keeps the version it replaced. Keep its backup path, and read [going back to the previous version](docs/INSTALL.md#going-back-to-the-previous-version).
</details>

<details>
<summary><b>Can I use it while driving?</b></summary>
<br>

Sport displays+ is meant for quick glances, like the factory sport displays. Change settings, edit limits and test new releases only while parked.
</details>

<details>
<summary><b>Why does a reading show STALE or <code>--</code>?</b></summary>
<br>

STALE means SupraLink still shows the last good value, but no new one has arrived in time. `--` means there is no valid reading, because it expired or the car does not report it. A dash for a few seconds after opening a page is normal. If readings stay blank, see [troubleshooting](docs/INSTALL.md#troubleshooting).
</details>

<details>
<summary><b>Why is the G meter area empty?</b></summary>
<br>

SupraLink only subscribes to the car's acceleration while G Meter is on screen, so the area only grows while the page is open. **Reset peak values** and an iDrive restart clear it.
</details>

<details>
<summary><b>Will my settings survive an update?</b></summary>
<br>

Yes. The Windows installer copies units, colors, peak markers, warning limits, tire profiles, shift points and the developer settings into the new release. NBTApps keeps them on an update and deletes them when you remove SupraLink. [#45](https://github.com/kchan438/supralink/issues/45) plans to keep them across a full reinstall too.
</details>

<details>
<summary><b>Does it work in my BMW?</b></summary>
<br>

SupraLink was laid out for the Supra and reads the Supra's engine computer. Other cars with the NBT Evo iDrive 6 head unit and a 1280 × 480 display can install it, but nobody has tested one yet. The [iDriveDeck](https://github.com/inotbarnacle/iDriveDeck) apps support more cars.
</details>

## For developers

| Folder | What is in it |
| --- | --- |
| [`native/supralink`](native/supralink/README.md) | The plugin, the diagnostic worker, the artwork and menu generators, and their tests. Its README covers signals, timing, display behavior and fixtures. |
| [`installer`](installer) | The desktop installer in Go for Windows and macOS, the dashboard payload it installs and the firmware compatibility registry |
| [`windows`](windows/README.md) | The setup script and the installer's own guide |
| [`macos`](macos/README.md) | The launcher and the guide in the Mac ZIP |
| [`nbtapps`](nbtapps/README.md) | The NBTApps package: manifest, install and remove scripts, catalogue listing and release steps |
| [`tools`](tools) | Build, packaging and test scripts |
| [`docs`](docs) and [`knowledge`](knowledge/README.md) | Notes on MOST, telemetry and the UI, design plans, previews and the evidence index |

**Test on Linux.** Run `bash tools/test-host.sh` with GCC, G++, Python 3 with Pillow, zlib development files and loopback access. It builds the host worker and exercises failover, recovery, tires, replay, local CDS pedals and both dashboard renderers.

**Build the vehicle binaries.** The local native build uses Ubuntu with Clang/LLD, Python with Pillow, a host C++ compiler and zlib development files. It runs the full-screen renderer and footer focus tests against the freshly generated atlas.

- To compile fresh vehicle binaries with the NC-218 Clang/LLD recipe, set `STAGED_ROOT` to the staged T24081I runtime, and set `IDRIVE_QNX_CLANG` and `IDRIVE_QNX_LD` to the ARM-capable Clang and LLD executables. The recipe reads `local-inputs/libc-imports.S` and the five QNX startup objects in `local-inputs/crt/`. Run `bash tools/build-native.sh`, then `python3 tools/package-windows.py --payload build/native/SupraLink` for a local Windows ZIP. Framework libraries and QNX runtime inputs are local prerequisites and are not part of this repository.
- The QNX SDP 6.5 build is also available in `native/supralink/build.sh`. Stage `SupraLink.xml` and `SupraLink_ALL_Images.zip` under the output directory's `SupraLink/` folder and set `SUPRALINK_VEHICLE_GATEWAY=installer` for a vehicle worker. The compiler takes generated headers from the output directory first and uses the checked-in headers under `assets/generated/` for the remaining artwork and profiles.

**Package a release.**

- Dashboard-only release: `python tools/package-dashboard.py --payload build/native/SupraLink`, then attach `build/SupraLink-Dashboard.zip` to the GitHub release. The installed app finds that asset and still supports the older Windows installer ZIPs.
- Windows desktop app: `python tools/package-windows.py --payload build/native/SupraLink --release TAG --setup` with NSIS 3.11 or newer and Go 1.27.3 or later in the 1.27 series. Download the pinned Go modules first with `go -C installer mod download`. The packager verifies both Windows architectures and their embedded payloads.
- Mac desktop app: `python3 tools/package-macos.py --payload build/native/SupraLink --release TAG` on macOS, Linux or Windows with the same Go version. It builds and verifies the Apple silicon and Intel executables. On a macOS runner, the CI also starts them from the extracted ZIP, the Intel build through Rosetta when the runner has it.
- NBTApps: `python3 tools/package-nbtapps.py --version VERSION --key KEY` builds the signed package and its catalogue record. [nbtapps/README.md](nbtapps/README.md) has the release steps.

Please do not commit head unit firmware or files copied from a car. Tests use synthetic data only.

## Credits and license

SupraLink builds on ID6 Apps and [iDriveDeck](https://github.com/inotbarnacle/iDriveDeck). Some native components in this repository came from the [iDriveDeck v0.7.18 Windows release](https://github.com/inotbarnacle/iDriveDeck/releases/tag/installer-v0.7.18). [NBTApps](https://github.com/tom-pryor/nbtapps) carries the wireless package. See the [project license](LICENSE), the [upstream licenses](licenses/) and the [Windows third-party notices](windows/Licenses/).

SupraLink is an independent project. It is not affiliated with, endorsed by or supported by Toyota or BMW. Toyota, GR Supra, BMW and iDrive are trademarks of their owners and are named here only to say what SupraLink works with.
