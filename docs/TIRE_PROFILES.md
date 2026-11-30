# Tire profiles

Open **Options → Tire profile**. Choose the model fitted to the car to apply its temperature colors to all four wheels. The head unit saves the model ID locally. The default is Michelin Pilot Sport 4 S. The other bundled profiles are Michelin Pilot Super Sport and Bridgestone Potenza RE-71RZ.

The colors describe the **factory TPMS sensor temperature**. The preset boundaries are owner-selected estimates. A green tile gives no assurance about available grip or appropriate inflation. Use the vehicle placard or your tire supplier's guidance for inflation. Pressure currently displays in PSI and has no profile-based color bands.

## Reading the colors

The default Pilot Sport 4 S profile illustrates how the classifier works. These numbers document the software's behavior.

| Sensor temperature for this preset | Color | Display meaning |
| --- | --- | --- |
| Below 95 °F | Blue | Warming |
| 95 °F to below 140 °F | Green | Within the estimated working band |
| 140 °F to below 158 °F | Orange | Hot |
| 158 °F and above | Red | Cooldown advisory |
| Temperature unavailable | Gray | Unknown |

## Adding a preset

The [bundled JSON catalog](../native/supralink/tire_temperature_profiles.json) is a snapshot of the supra-can catalog. Each model has a stable ID, picker name, category, product source, three temperature boundaries and a calibration status. A product link identifies the tire. Threshold provenance records who chose the numbers and how they were obtained.

1. Copy an existing profile object. Give the new tire a unique ID shorter than 96 UTF-8 bytes. Keep existing IDs, which are stored in owner preferences.
2. Record the model, source and calibration status. For owner estimates, use `provisional_owner_selected`. Enter `cold_below`, `hot_at` and `very_hot_at` as finite, strictly increasing Celsius values. The default example uses 35, 60 and 70. Equality selects the hotter band.
3. Regenerate the dashboard resources using the repository's native build. The generator reads the same catalog for the picker and compiled thresholds. It also accepts an alternative catalog via `resources.py --profiles PATH`. Keep any upstream catalog sync in the same review.
4. Run `bash tools/test-host.sh` and check the four wheel positions at the boundaries. Check that the native picker saves the model and that the selection survives a restart on the target before claiming vehicle validation.

Manual editing and independent pressure colors are proposed in [issue #2](https://github.com/kchan438/supralink/issues/2). The shipped picker selects presets.
