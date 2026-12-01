# Sport Ribbon on the 2023 GR Supra

## HUD resolution and layout

The native pixel dimensions of the GR Supra windshield projector and the bounds available to custom gauges remain unverified. Toyota's 2023 brochure identifies a full-color HUD. Its 8.8-inch specification describes the center display. [2023 GR Supra brochure](https://www.toyota.com/content/dam/toyota/brochures/pdf/2023/grsupra_ebrochure.pdf)

The ID6 Apps tach runs from x = 0 to x = 116 in local drawing coordinates and places boost in separate factory text fields. The renderer uses a cluster color index. Its 6,700 RPM marker thickens the last section of an 8,000 RPM scale. Upstream documents windshield tests on F3X vehicles. [HUD renderer](https://github.com/inotbarnacle/ID6_apps_prerelease/blob/main/source/native/src/workers/hud_shape.cpp#L71-L145) · [Upstream vehicle testing and photos](https://github.com/inotbarnacle/ID6_apps_prerelease#hud-gauges)

The underlying BMW 6WA profile records approximate drawing bounds of x = 0–199 and y = 0–129 from an F20, with clipping estimated from photos. The cluster theme chooses the RGB color for a given fill role. The same library has a separate J29 path that sends maneuver data to the cluster. These sources leave both arbitrary ribbon geometry and a selectable red fill on the Supra open for verification. [6WA profile](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/blob/47ff0ae89712f2b5cbfe743cc8b7ff413ed235cc/milestone-7/src/cluster/hud6wa_profile.hpp#L25-L55) · [J29 maneuver display](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/blob/47ff0ae89712f2b5cbfe743cc8b7ff413ed235cc/milestone-7/src/cluster/j29_display.cpp#L54-L92)

## Redline cue

The selected preview groups speed and boost beneath the taller tach ribbon beside the speed-limit sign. Both readouts share a baseline, with 57-unit digits and 23-unit labels in the preview's SVG coordinate system. If boost looks too large on the windshield, restore its previous 38-unit digits and 21-unit PSI label.

Toyota documents the factory shift lights in the instrument cluster. In Sport mode on equipped cars, orange segments illuminate progressively, followed by steady red at the shift point. The display flashes red when the engine reaches maximum speed and fuel cut begins. The manual gives no numeric flash threshold. A road test reports a 7,000 RPM redline for the stock 2023 3.0 manual. A factory windshield flash at that RPM remains unverified. [2023 GR Supra owner's manual, Shift lights](https://s3.amazonaws.com/otpc/manuals/2023-Toyota-Supra-Manual.pdf#page=145) · [2023 3.0 manual road test](https://www.caranddriver.com/reviews/a41096194/2023-toyota-gr-supra-manual-drive/)

Below the shift cue, each tach segment switches on in one step and keeps its assigned color as the next segment lights. The green shift cue and redline take over all eight segments.

| Engine speed | Sport Ribbon |
|---|---|
| Below 6,000 RPM | Warm gray bars switch on at 1,000, 3,000 and 5,000 RPM in the preview |
| 6,000–6,899 RPM | Blue bars switch on at 6,000, 6,500 and 6,700 RPM |
| 6,900–6,999 RPM | All eight bars flash green together |
| 7,000 RPM and above | All eight bars hold steady red |

Apply the corresponding band as RPM falls. Suppress the flash immediately if RPM goes stale or a factory message takes priority. Keep boost steady and reserve the factory positions for speed and the speed-limit sign. Preview the transitions with recorded or simulated RPM. Verify drawable bounds, palette and notification priority on the parked Supra before installer packaging.
