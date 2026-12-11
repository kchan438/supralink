# SupraLink installer for macOS

Installs the five-page SupraLink dashboard from a Mac with Apple silicon or an Intel processor. It is the same installer as the Windows one: it runs the same compatibility check and the same installation over a wired ENET connection. Instead of its own window, it opens in your web browser. Like the Windows installer, it needs the 1280 × 480 display and accepts any NBT Evo iDrive 6 software. SupraLink is tested on NBTevo_T24081I. The full guide is at <https://github.com/kchan438/supralink/blob/main/docs/INSTALL.md>.

## What you need

- An ENET cable, OBD-II to Ethernet, and a USB-C Ethernet adapter if your Mac has no Ethernet port. macOS gives the adapter a 169.254.x.x address by itself.
- Temporary SSH access to the head unit. The installer signs in over SSH but does not switch SSH on. Enable it with your SSH tool before you start, for example the Bavarian SSH Client, which is also available for macOS.

## Prepare once at home

1. Double-click the ZIP to extract it. Keep the files together in the extracted folder.
2. macOS blocks programs from developers it cannot verify. Remove the download mark from the folder once. Open Terminal, type `xattr -dr com.apple.quarantine ` with a space at the end, drag the extracted folder into the Terminal window and press Return.
3. Double-click **Open SupraLink Installer.command**. A Terminal window opens, and the installer appears in your browser. It brings the SupraLink release of this ZIP along, listed as **Bundled dashboard**, so it needs no internet at the car.

## Check compatibility and install while parked

1. Park, switch the ignition on and wake iDrive. Connect the ENET cable between the car's OBD port and the Mac, and enable temporary SSH on the head unit.
2. Double-click **Open SupraLink Installer.command** and keep **Bundled dashboard** selected. **Connection settings → Check this PC for a saved key** checks the SSH agent of your Mac.
3. Choose **Check compatibility**. Accept the head unit's SSH fingerprint when the Mac is connected directly to your car by cable. If macOS asks whether Terminal may find devices on your local network, choose **Allow** and check again.
4. Choose **Install SupraLink** and confirm. Enter the head unit password from your SSH tool, or leave the field empty to sign in with a key loaded in the SSH agent. Keep iDrive awake until the installer reports success, and save the backup path it shows.
5. Hold the volume knob until the screen goes dark, about 30 to 45 seconds, then release it. When the menu returns, open **My Vehicle → Sport displays+**. Older releases call it **SupraLink**.

When you are done, close the browser tab and press Control-C in the Terminal window.

## If something does not work

| Problem | What to do |
| --- | --- |
| macOS says the file cannot be opened or is damaged | Repeat step 2 of the preparation with the extracted folder. |
| No head unit answers over ENET | Check the cable and that SSH is enabled. Turn Wi-Fi off and check again. If you declined the local network question, turn on **Terminal** under **System Settings → Privacy & Security → Local Network**. |
| The browser does not open | Copy the address shown in the Terminal window into your browser. |

The Mac installer has passed automated tests on macOS, but nobody has installed SupraLink in a car from a Mac yet. Please report how it went at <https://github.com/kchan438/supralink/issues>.
