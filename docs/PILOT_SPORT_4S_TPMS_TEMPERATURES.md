# Michelin Pilot Sport 4 S temperature evidence

The question for SupraLink is which **factory wheel-sensor reading** marks the start of the warm or hot range for a Pilot Sport 4 S on a GR Supra. The manufacturer guidance and instrumented tests reviewed below do not establish either cutoff.

| Source | Measurement or guidance | What it establishes |
| --- | --- | --- |
| [Michelin Japan, Pilot Sport 4 S](https://www.michelin.co.jp/auto/tyres/michelin-pilot-sport-4-s/) | Michelin advises gradually warming the tires over 3–6 laps on a circuit. Its winter guidance cites outdoor air at or below 7°C (about 45°F). | The lap count describes a warm-up procedure. The 7°C figure describes cold-weather use. Neither supplies a TPMS operating target. |
| [FAT/VDA rolling-resistance study, Figure 25 and Table 4](https://www.vda.de/dam/jcr%3A396a261d-bbfd-4435-b86b-cfe27ac66a51/FAT-Schriftenreihe_325.pdf?mode=view#page=48) | A 225/35 ZR19 Pilot Sport 4 S reached a steady belt temperature of 47°C (about 117°F) on a laboratory drum at 80 km/h, with 25°C ambient air, a 500 kg load and 2.5 bar inflation. | This is a measurement of the tire construction under a specified rolling load. The experiment measured rolling resistance. It does not identify peak grip, a cooldown point or the corresponding Supra TPMS value. |
| [Michelin 2016 track seminar, slide 34](https://www.pca.org/sites/default/files/Tire_Technology-Calder%28Michelin%29TTE-2016.pdf#page=34) | A general track-use slide gives 160°F for grip building, 180°F for peak grip and 200°F for grip falling off. It specifies a probe thermocouple. | The slide does not identify the Pilot Sport 4 S. Those probe readings cannot be entered as factory wheel-sensor thresholds. |

## Meaning of the programmed colors

The closest firsthand dashboard example I found came from a Mercedes owner in Dubai. The owner identified the tires as Michelin Pilot 4S MO1 and reported 76°C (169°F) at the front wheels in 48°C (118°F) outside air. The post includes a dashboard photo but no grip measurements or observed onset of overheating. It shows a wheel-sensor reading under one set of conditions on a different vehicle. [Owner's original report](https://mbworld.org/forums/w213-s213-c238-a238-e-2017-2023-e-43-e-53-e-63-e-63s-sedan-wagon-coupe-cab/892972-tire-temperature-tpms.html)

The former SupraLink Pilot Sport 4 S profile changed to green at 95°F (35°C), orange at 140°F (60°C), and red at 158°F (70°C). The catalog records these as **provisional owner-selected estimates**. The manual editor carries the first two cutoffs forward on upgrade, so Hot begins at 140°F for that profile. Owners can change either cutoff. Establishing a relationship to grip loss would require measurements of both the wheel-sensor readings and tire behavior on the same car. [Legacy profile and calibration status](../native/supralink/tire_temperature_profiles.json)
