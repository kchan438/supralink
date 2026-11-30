# SupraLink installer

Installs the five-page SupraLink dashboard for NBTevo_T24081I and the 1280 × 480 panel. SupraLink uses its historical BoostDeck plugin directory.

## Connecting to the Supra

1. Extract the entire ZIP on the Surface. Run **Open SupraLink Installer.cmd**. It selects the executable for your processor and opens a local browser page.
   To check before going to the car, open **Connection settings → Check this PC for a saved key**. This reads the local agent’s key availability. The head unit determines whether a key is authorized when you connect.
2. Park the car, wake iDrive, connect over wired ENET, and use the same authorized service connection you used for the original ID6Apps installation.
3. Choose **Check compatibility** and verify the head-unit fingerprint. The installer tries the existing service connection and keys available to the Windows OpenSSH agent. If the head unit accepts one, the check proceeds automatically. If it requires another credential, the installer then offers a service password field. An earlier installation by itself does not enroll a key on the car. Check the reported firmware, display and diagnostic gateway.
4. Choose **Install SupraLink** and confirm. Keep iDrive awake through verification. Save the backup path shown on success.
5. Restart iDrive while parked and open **My Vehicle → SupraLink**. Check the live readings. AFR uses BoostDeck’s measured-lambda signal. Each tire reports its own pressure and temperature. Compare each corner with the factory tire screen once it has readings.

Turn the iDrive knob or tap a footer icon to change pages. Oil pressure appears below AFR on Home. Tap a temperature tile to change its units. The blue bar displays the driver’s accelerator percentage. The red bar displays the numeric brake-contact percentage reported by CDS. Both update in the head unit. While parked, press and release each pedal separately and check its bar. A valid zero shows 0%. Missing or out-of-range readings show a dash.


Under Options, choose Tire profile to set the temperature bands for all four wheels. The head unit saves the selection.

The dashboard prefers HSFZ. Repeated connection or read failures switch engine gauges to MOST. The collector periodically retries HSFZ and returns when it recovers. A separate factory Vehicle reader supplies available tire pressures and temperatures while HSFZ readings are stale. The pedal bars use local CDS.

The simulated transport tests exercised fallback and recovery. Vehicle behavior on T24081I still needs a parked check.

Check **Options → SupraLink on full screen**. Uncheck it or press iDrive **Back** to return to the standard dashboard. Both views share the selected page, preferences and diagnostic worker. Full-screen display and controller behavior on T24081I require a parked hardware check.
