# SupraLink Installer for Android

An Android app that runs the same Go installer as the Windows and Mac packages and shows its page in a WebView. The installer finds the head unit through the phone's own connection: Ethernet tethering, an ENET adapter or Wi-Fi.

**Status:** experimental. The app has run in the Android emulator against a simulated head unit, from the release list and download to the compatibility check, and on a Supra with the phone on an ENET cable.

## Build

`tools/package-android.py` builds and signs the APK in `build/android/`. It needs:

- Go, as for the other installers;
- a JDK 17 or later;
- an Android SDK with build-tools and a platform, set in `ANDROID_HOME`;
- an Android NDK in `ANDROID_NDK_HOME` only for the `x86_64` and `armeabi-v7a` ABIs. The default `arm64-v8a` needs none;
- a keystore, given with `--keystore`. A missing one is created. Its password comes from `SUPRALINK_KEYSTORE_PASSWORD`.

```text
python tools/package-android.py --payload build/native/SupraLink --keystore <path to keystore>
```

Keep the keystore outside the repository. Android installs an update over the app only when it is signed with the same key.

## How it works

- `MainActivity.java` starts the installer, shipped as `lib/<abi>/libsupralinkinstaller.so` so that Android lets it run, with `-no-browser`, reads the local URL it prints and opens it in the WebView. It writes the phone's DNS servers to a file for the installer, because Go has no resolver on Android without cgo.
- Target SDK 28 keeps the installer's view of the phone's network interfaces. Clear-text traffic is allowed only to `127.0.0.1`.
- `installer/phone*.go` holds the Android-specific head unit search. On each wired interface it first sends the vehicle identification broadcast, as the laptop does, and checks the gateway that answers. Without a gateway it looks for the head unit's SSH port.
- **Add local build…** opens the phone's file picker for a dashboard ZIP.
