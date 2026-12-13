# B58 DME scan catalog

[Run the Windows scanner](../SCANNER.md) · [Searchable HTML report](idle-comparison.html) · [Spreadsheet CSV](idle-comparison.csv) · [SupraLink](../../README.md)

We queried the engine computer at **0x12** on one parked B58 Toyota GR Supra with **NBTevo_T24081I** on December 12, 2026. The two MOST scans returned the same set of 429 positive responses. Of those, **380 also answered positively over HSFZ** and **49 timed out**. The HSFZ scan found no additional positive identifiers.

Every request is listed below. Use **Ctrl+F** to find a name or request such as `224807`. For filters and reply bytes, open the HTML file link, choose **Download raw file**, then open the saved file locally. It works offline. The CSV has one row per measurement. Import request and reply columns as **text** to keep leading zeros and hex digits.

[Selected readings](#selected-readings) · [How to interpret results](#how-to-interpret-results) · [Standard OBD](#standard-obd) · [Enhanced B58](#enhanced-b58) · [Sources](#sources)

## What returned data

Each pass sent 543 enhanced UDS reads (service `22`) and 35 standard OBD reads (service `01`). We tested the two routes separately. Wired ENET connected the laptop to the head unit for the MOST runs and to the gateway for HSFZ. An earlier failed gateway connection sent no DME requests and is excluded.

| Scan | Positive | Negative | Timeout | Decoded measurements | Median positive reply |
| --- | ---: | ---: | ---: | ---: | ---: |
| Earlier MOST | 429 | 149 | 0 | 414 | 58 ms |
| Warm idle MOST | 429 | 149 | 0 | 414 | 57 ms |
| Warm idle HSFZ | 380 | 124 | 74 | 367 | 17 ms |

| Request family | Requests | MOST positive / negative / timeout | HSFZ positive / negative / timeout |
| --- | ---: | ---: | ---: |
| Standard OBD | 35 | 34 / 1 / 0 | 33 / 1 / 1 |
| Enhanced B58 | 543 | 395 / 148 / 0 | 347 / 123 / 73 |

All **504** HSFZ replies agreed with MOST on acceptance or rejection. Of the 74 HSFZ timeouts, 49 had positive MOST replies and 25 had negative MOST replies. The HSFZ timeouts accounted for about 185 seconds of waiting. HSFZ had a lower median for successful reads in this survey. A dashboard polling a smaller set of signals could behave differently.

## Selected readings

The two warm passes were several minutes apart. These are individual samples with reference scaling. The scanner read each identifier once per pass.

| Request | Measurement | Warm MOST | Warm HSFZ |
| --- | --- | ---: | ---: |
| `224807` | Engine speed | 655.5 RPM | 654.5 RPM |
| `224436` | Oil pressure | 2,499 hPa | 2,515 hPa |
| `224402` | Oil temperature after filter | 105.75 °C | 109.5 °C |
| `224300` | Coolant temperature | 99.56 °C | Timeout |
| `0105` | Standard OBD coolant temperature | 101 °C | 104 °C |
| `224205` | Boost pressure, absolute | 1,010.16 hPa | Timeout |
| `22580F` | Intake air temperature | 32.25 °C | 36 °C |
| `225658` | Rail pressure | 12.792 MPa | 13.020 MPa |
| `2256C1` | Rail pressure target | 12.998 MPa | 12.998 MPa |
| `224650` | Transmission temperature reported by the DME | 99.75 °C | 105 °C |

**Practical findings**

- The standard coolant PID answered on HSFZ even though the enhanced request timed out. Compare both readings across conditions before treating one as a substitute.
- The DME returned a transmission temperature. We did not query the transmission controller or establish direct EGS access.
- Pump speed request `2258EA` and current request `2258ED` received `7F 22 31` on both routes. `225910` reported a target of zero on MOST. A target alone cannot establish actual pump speed.
- The MOST payload changed between passes for 233 of the 578 requests. The CSV shows 226 changes directly. The other seven involve withheld values. Counts include all observations, including those with withheld values. Unchanged bytes can be legitimate at idle. Confirm the sensor and scaling independently before using a value in a gauge.

## How to interpret results

- **Positive** means the reply echoed the request identifier with service `62` or `41`. For example, `22 48 07` returned `62 48 07 05 1F` on warm MOST. The data word `051F` is 1,311, which the RPM decoder divides by two.
- **NRC 31** means the ECU returned `7F 22 31` for this read. **NRC 12** is the observed `7F 01 12` response to `0155`. A refusal describes this test session. **Timeout** means no matching final reply arrived by the deadline. Support remains unknown.
- **Check sentinel** flags a possible unavailable marker. **Unexpected length** means the payload differs from the scanner's expected layout. **Sensor absent** means its presence bit was clear. All three can occur in positive replies.
- Four PIDs each have two fields, giving **582 measurements** for 578 requests. For example, `0167` reported sensor 1 with sensor 2 absent. Values in multi-field rows follow the label order. Each MOST pass has 15 sentinel flags, three length mismatches and one absent field. HSFZ has 13, three and one respectively.
- The original workbooks reported 417 decoded measurements on each MOST pass and 369 on HSFZ. Rechecking the same bytes with scanner v0.1.3 flags `7FFF` for the air damper positions (`224ACC`, `224ACD`) and estimated spark plug temperature (`2255A5`). These repeated values may indicate unavailable data. They still count as positive replies. For `225572` the same bytes represent 0 A under the reference formula.
- **Withheld** retains the positive outcome while omitting selected mileage, usage and service-history values and bytes. The public files exclude timestamps, original workbooks and journals. The scanner includes 33 PT-CAN signals for reference only. These runs did not capture passive bus traffic.
- An offline IDEmu check reproduced rounded RPM and oil pressure on the Oil & Cooling page from both warm journals. The HSFZ preview used the guest's MOST bridge. Grouped replies were reconstructed from separate reads. This checks decoding and display behavior only.

## Standard OBD

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `0104` | Calculated Load | 9.019608 % | 6.27451 % | 6.27451 % |
| `0105` | Engine Coolant Temp | 46 °C | 101 °C | 104 °C |
| `0106` | Short-Term Fuel Trim - Bank 1 | 0 % | -0.78125 % | 0 % |
| `0107` | Long-Term Fuel Trim - Bank 1 | -0.78125 % | -2.34375 % | -1.5625 % |
| `010B` | Intake Manifold Pressure | 13.778633 psia | 13.778633 psia | 13.778633 psia |
| `010C` | Engine Speed | 660.5 RPM | 653.5 RPM | 653 RPM |
| `010D` | Vehicle Speed | 0 Kph | 0 Kph | 0 Kph |
| `010E` | Timing Advance | 1.5 degrees | 10.5 degrees | 12 degrees |
| `010F` | Intake Air Temperature | 21 °C | 33 °C | 37 °C |
| `0111` | Throttle Position | 13.72549 % | 12.941176 % | 12.941176 % |
| `0115` | O2 Sensor 2 - Bank 1 (volts)<br>O2 Sensor 2 - Bank 1 (%) | 0.745 volts<br>Check sentinel | 0.795 volts<br>Check sentinel | 0.76 volts<br>Check sentinel |
| `011F` | Time Since Engine Start | 222 seconds | 1207 seconds | 1617 seconds |
| `0121` | Mileage With MIL On | Withheld | Withheld | Withheld |
| `012E` | Commanded Evap Purge | 40.392157 % | 39.607843 % | 40 % |
| `012F` | Fuel Level | 97.647059 % | 95.686275 % | 95.686275 % |
| `0130` | Warmups Since Code Clear | Withheld | Withheld | Withheld |
| `0131` | Mileage Since Code Clear | Withheld | Withheld | Withheld |
| `0133` | Barometric Pressure | 14.648863 psia | 14.648863 psia | 14.648863 psia |
| `0134` | O2 Sensor 1 - Bank 1 - Air/Fuel (lambda)<br>O2 Sensor 1 - Bank 1 - Air/Fuel (mA) | 0.993149 lambda<br>-0.023438 mA | 0.999741 lambda<br>-0.007812 mA | 0.999252 lambda<br>-0.007812 mA |
| `013C` | Catalyst Temp - Bank 1 S1 | 376.3 °C | 425.4 °C | 411.1 °C |
| `0142` | ECU Voltage | 14.88 volts | 14.9 volts | 14.88 volts |
| `0143` | Absolute Engine Load | 18.823529 % | 13.72549 % | 14.117647 % |
| `0144` | Commanded Air/Fuel Ratio | 1.000015 lambda | 1.000015 lambda | 1.000015 lambda |
| `0145` | Relative Throttle Position | 3.137255 % | 2.352941 % | 2.352941 % |
| `0146` | Ambient Air Temperature | 14 °C | 18 °C | 17 °C |
| `0147` | Absolute Throttle Position B | 13.72549 % | 12.941176 % | 12.941176 % |
| `0149` | Accelerator Pedal Position D | 14.509804 % | 14.509804 % | 14.509804 % |
| `014A` | Accelerator Pedal Position E | 14.509804 % | 14.509804 % | 14.509804 % |
| `014C` | Throttle Actuator | 3.921569 % | 3.137255 % | 2.745098 % |
| `0155` | Short-Term Fuel Trim 2 - Bank 1 | NRC 12 | NRC 12 | NRC 12 |
| `0156` | Long-Term Fuel Trim 2 - Bank 1 | Unexpected length | Unexpected length | Unexpected length |
| `015C` | Engine Oil Temperature | 48 °C | 108 °C | 111 °C |
| `0162` | Actual Torque | 9 % | 6 % | Timeout |
| `0167` | Engine Coolant Temp - Sensor 1<br>Engine Coolant Temp - Sensor 2 | 46 °C<br>Sensor absent | 102 °C<br>Sensor absent | 104 °C<br>Sensor absent |
| `0168` | Intake Air Temperature - Sensor 1<br>Intake Air Temperature - Sensor 2 | Unexpected length<br>Unexpected length | Unexpected length<br>Unexpected length | Unexpected length<br>Unexpected length |

## Enhanced B58

[42xx](#dids-42xx) · [43xx](#dids-43xx) · [44xx](#dids-44xx) · [45xx](#dids-45xx) · [46xx](#dids-46xx) · [47xx](#dids-47xx) · [48xx](#dids-48xx) · [4Axx](#dids-4axx) · [4Bxx](#dids-4bxx) · [54xx](#dids-54xx) · [55xx](#dids-55xx) · [56xx](#dids-56xx) · [57xx](#dids-57xx) · [58xx](#dids-58xx) · [59xx](#dids-59xx) · [63xx](#dids-63xx) · [64xx](#dids-64xx) · [65xx](#dids-65xx)

### DIDs 42xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `224201` | Ambient pressure | 1010.3125 hPa | 1010.46875 hPa | Timeout |
| `224205` | Boost pressure | 1008.203125 hPa | 1010.15625 hPa | Timeout |
| `224206` | Mass flow through throttle valve bank 1 | 13.28125 kg/h | 9.34375 kg/h | 9 kg/h |

### DIDs 43xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `224300` | Coolant temperature | 43.96 °C | 99.56 °C | Timeout |
| `224306` | Confirmed target speed electr. water pump | NRC 31 | NRC 31 | Timeout |
| `224307` | Status message electr. water pump | NRC 31 | NRC 31 | NRC 31 |
| `224310` | Target temperature coolant | 105 | 105 | 105 |

### DIDs 44xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `224402` | Oil temperature after filter | 42.75 °C | 105.75 °C | 109.5 °C |
| `224403` | Fuel consumption since the last oil change | Withheld | Withheld | Timeout |
| `224404` | Kilometers of oil | NRC 31 | NRC 31 | NRC 31 |
| `224408` | Oil temperature unfiltered | 38.66 °C | 93.96 °C | 101.46 °C |
| `224409` | Unfiltered oil level | 74.704 mm | 74.704 mm | 74.704 mm |
| `224411` | Remaining distance derived from fuel consumption | NRC 31 | NRC 31 | Timeout |
| `224412` | Oil life | NRC 31 | NRC 31 | NRC 31 |
| `224421` | Oil pressure regulator P component | 0.004974 | 0.000946 | 0 |
| `224422` | Oil pressure regulator I component | 0.104675 | 0.009918 | -0.001923 |
| `224423` | Oil pressure regulator D component | -0.001068 | -0.019348 | -0.012756 |
| `224425` | Oil temperature in the sump | 25 °C | 83 °C | Timeout |
| `224426` | Actual operating mode, oil pressure control | 2 | 2 | 2 |
| `22442C` | Raw value oil level | 94 mm | 101 mm | 101 mm |
| `22442F` | Relative engine oil level in cl above minimum | Check sentinel | Check sentinel | Check sentinel |
| `224436` | Actual oil pressure value (absolute pressure) | 2484 hPa | 2499 hPa | 2515 hPa |

### DIDs 45xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `224501` | Integrated offset stroke adaptation | -0.031 | -0.032 | -0.032 |
| `224505` | Target angle (inlet VANOS) | -12.90625 ° KW | -12.101562 ° KW | -12.101562 ° KW |
| `224506` | Angle of the inlet NW flanks relative to the crankshaft | 426.40144 ° KW | 63.149425 ° KW | 63.85255 ° KW |
| `224507` | Angle of the outlet NW flanks relative to the crankshaft | 568.916113 ° KW | 205.246617 ° KW | 569.267675 ° KW |
| `224516` | Status VVT stop learning (internal) | 1 | 1 | 1 |
| `224520` | Effective engine power | 0.045776 | 0 | 0 |
| `224521` | Fuel mass flow | 0.9 kg/h | 0.7 kg/h | 0.6 kg/h |
| `224522` | Fuel mass homogeneous as target value, cylinder 1 | 8.499107 mg/stroke | 5.192721 mg/stroke | 5.192721 mg/stroke |
| `224523` | Fuel mass homogeneous as target value, cylinder 2 | 8.838224 mg/stroke | 5.31989 mg/stroke | 5.277501 mg/stroke |
| `224524` | Fuel mass homogeneous as target value, cylinder 3 | 8.499107 mg/stroke | 5.277501 mg/stroke | 5.150332 mg/stroke |
| `224525` | Fuel mass homogeneous as target value, cylinder 4 | 8.414328 mg/stroke | 4.853605 mg/stroke | 4.853605 mg/stroke |
| `224526` | Fuel mass homogeneous as target value, cylinder 5 | 8.711055 mg/stroke | 5.023163 mg/stroke | 4.768826 mg/stroke |
| `224527` | Fuel mass homogeneous as target value, cylinder 6 | 8.753445 mg/stroke | 4.938384 mg/stroke | 4.768826 mg/stroke |
| `22452A` | Setpoint outlet spread variable NWS | 119.2 ° KW | 119.2 ° KW | Timeout |
| `22452B` | Setpoint inlet spread variable NWS | 110.3 ° KW | 110.3 ° KW | 110.3 ° KW |
| `22452C` | Actual value of the outlet spread | 120.4 ° KW | 120.2 ° KW | 120.3 ° KW |
| `22452E` | Actual value inlet spread | 110 ° KW | 110.2 ° KW | 110 ° KW |
| `224530` | Injection mode, cylinder 1 | 1 | 4 | 4 |
| `224531` | Injection mode, cylinder 2 | 1 | 4 | 4 |
| `224532` | Injection mode, cylinder 3 | 1 | 4 | 4 |
| `224533` | Injection mode, cylinder 4 | 1 | 4 | 4 |
| `224534` | Injection mode, cylinder 5 | 1 | 4 | 4 |
| `224535` | Injection mode, cylinder 6 | 1 | 4 | 4 |
| `224536` | Control difference boost pressure - bank-specific bank 1 | 2.125 hPa | 0.375 hPa | 1.5 hPa |
| `224537` | Control difference boost pressure - bank-specific bank 2 | NRC 31 | NRC 31 | NRC 31 |

### DIDs 46xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `224600` | Throttle valve angle related to the lower stop | 4.578125 % | 3.125 % | 3.109375 % |
| `224601` | Target value for throttle valve angle, based on (lower) stop | 4.490662 % | 3.22113 % | 3.025818 % |
| `224603` | Inlet valve lift setpoint filtered | 0.336 mm | 0.298 mm | 0.294 mm |
| `224604` | Output current of the machine | NRC 31 | NRC 31 | NRC 31 |
| `224606` | Current battery current | NRC 31 | NRC 31 | NRC 31 |
| `22460D` | Correction value shutdown | NRC 31 | NRC 31 | NRC 31 |
| `22460E` | Distance to starting ability | NRC 31 | NRC 31 | NRC 31 |
| `224617` | Decreased moment of the electric machine | 45.4 Nm | 26.6 Nm | 24.6 Nm |
| `224650` | Transmission temperature | 43.5 °C | 99.75 °C | 105 °C |
| `224653` | Sensor voltage position sensor electrical wastegate | 4.036865 V | 4.018555 V | Timeout |
| `224654` | Raw value position sensor electrical wastegate | 0.373047 mm | 0.483398 mm | 0.454102 mm |
| `224655` | Sensor voltage position sensor electrical wastegate bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `224656` | Raw value position sensor electrical wastegate bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `224659` | Should position EEC | 0 mm | 0 mm | 0 mm |
| `22465A` | Should position EWG 2 | NRC 31 | NRC 31 | NRC 31 |
| `224683` | Speed gear input | 0 RPM | 0 RPM | 0 RPM |

### DIDs 47xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `224703` | Offset corrected probe voltage in front of Kat of a broadband lambda probe bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `224712` | Number of dense EVAP systems recognized by diagnosis | 221 | 221 | 221 |

### DIDs 48xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `224807` | Engine speed | 664.5 RPM | 655.5 RPM | 654.5 RPM |
| `224808` | Target idle speed | 662 RPM | 660 RPM | 660 RPM |
| `22480B` | Normalized accelerator pedal angle | 0 % | 0 % | 0 % |
| `22480C` | Target filling | 17.484375 % | 13.546875 % | 13.007812 % |
| `22480D` | Is the longitudinal slope of the roadway | -0.2 ° | -0.15 ° | -0.2 ° |
| `224810` | Is banked road surface | -1.75 ° | -1.75 ° | -1.8 ° |
| `224811` | Vehicle longitudinal acceleration | 0 m/s² | 0 m/s² | 0 m/s² |
| `224812` | Vehicle lateral acceleration (positive and negative) | -0.292187 m/s² | -0.3125 m/s² | -0.342187 m/s² |
| `2248D0` | Estimation of the distance until the OPF is fully loaded with ash | Withheld | Withheld | Withheld |

### DIDs 4Axx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `224A00` | Average distance between critical DMF faults | NRC 31 | NRC 31 | NRC 31 |
| `224A01` | Average value of the time interval between critical ZMS faults | NRC 31 | NRC 31 | NRC 31 |
| `224A12` | Heating voltage in front of the cat of a broadband lambda probe (ADC value) bank 2 | NRC 31 | NRC 31 | Timeout |
| `224A1D` | Brake booster pressure sensor voltage | 0 V | 0 V | 0 V |
| `224A21` | Coolant temperature (sensor value) after low-pass filtering | 44.06 °C | 99.76 °C | 105.56 °C |
| `224A2D` | Intake manifold absolute pressure measured | 961.640625 hPa | 960.625 hPa | Timeout |
| `224A30` | Uneven running of cylinder 1 | -1.4375 rad/s² | 0.5 rad/s² | Timeout |
| `224A31` | Uneven running cylinder 2 | 1.25 rad/s² | 1.625 rad/s² | 1.625 rad/s² |
| `224A32` | Uneven running cylinder 3 | -4.5625 rad/s² | 0.8125 rad/s² | Timeout |
| `224A33` | Uneven running cylinder 4 | -0.5625 rad/s² | 1.4375 rad/s² | -2.75 rad/s² |
| `224A34` | Uneven running cylinder 5 | -0.1875 rad/s² | -0.5625 rad/s² | 0.375 rad/s² |
| `224A35` | Uneven running cylinder 6 | -2.3125 rad/s² | -0.375 rad/s² | -2.125 rad/s² |
| `224A37` | Normalized reference level knock control cylinder 1 | 0.0441 V*ms | 0.030991 V*ms | Timeout |
| `224A38` | Normalized reference level knock control cylinder 2 | 0.028506 V*ms | 0.021131 V*ms | 0.025047 V*ms |
| `224A39` | Normalized reference level knock control cylinder 3 | 0.039494 V*ms | 0.028201 V*ms | Timeout |
| `224A3A` | Normalized reference level knock control cylinder 4 | 0.047689 V*ms | 0.031709 V*ms | 0.036069 V*ms |
| `224A3B` | Normalized reference level of knock control cylinder 5 | 0.028499 V*ms | 0.025097 V*ms | 0.028881 V*ms |
| `224A3C` | Normalized reference level of knock control cylinder 6 | 0.029508 V*ms | 0.028719 V*ms | 0.03091 V*ms |
| `224A43` | Uneven running cylinder 7 | NRC 31 | NRC 31 | NRC 31 |
| `224A44` | Uneven running cylinder 8 | NRC 31 | NRC 31 | NRC 31 |
| `224A45` | Uneven running cylinder 9 | NRC 31 | NRC 31 | NRC 31 |
| `224A46` | Uneven running cylinder 10 | NRC 31 | NRC 31 | NRC 31 |
| `224A47` | Uneven running cylinder 11 | NRC 31 | NRC 31 | NRC 31 |
| `224A48` | Uneven running cylinder 12 | NRC 31 | NRC 31 | NRC 31 |
| `224A49` | Firing angle cylinder 1 | 3.7 ° KW | 9 ° KW | 11.5 ° KW |
| `224A4A` | Firing angle cylinder 2 | 3 ° KW | 9.9 ° KW | 10.3 ° KW |
| `224A4C` | Firing angle cylinder 3 | 1.3 ° KW | 10.2 ° KW | 9.6 ° KW |
| `224A4D` | Firing angle cylinder 4 | 3.5 ° KW | 6.7 ° KW | 9.5 ° KW |
| `224A4E` | Firing angle cylinder 5 | 4.1 ° KW | 8 ° KW | 11.7 ° KW |
| `224A4F` | Firing angle cylinder 6 | 3.5 ° KW | 7.2 ° KW | 9.3 ° KW |
| `224A51` | Lambda actual value sensor 1 bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `224A5B` | Normalized heating output of lambda probe 2 behind cat bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `224A6C` | Correction factor for the amount of fuel | 0 % | 0 % | 0 % |
| `224A77` | Output duty cycle for tank vent valve | 52.806091 % | 0 % | 53.297424 % |
| `224A94` | Saved camshaft target angle exhaust | 0.796875 ° KW | 0.796875 ° KW | 0.796875 ° KW |
| `224A9D` | Multiplicative mixture correction of the mixture adaptation | 1.002899 | 0.995361 | 1.025879 |
| `224A9E` | Multiplicative mixture correction of mixture adaptation bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `224AB0` | Boost pressure setpoint | 1010.117188 hPa | 1010.46875 hPa | 1010.625 hPa |
| `224AB1` | Vehicle speed | 0 km/h | 0 km/h | Timeout |
| `224ACC` | Air damper - target position in steps | Check sentinel | Check sentinel | Check sentinel |
| `224ACD` | Air damper - actual position in steps | Check sentinel | Check sentinel | Check sentinel |
| `224AD2` | Air flap - upper air flap status | 0 | 0 | Timeout |
| `224AD3` | Air flap - lower air flap status | NRC 31 | NRC 31 | NRC 31 |
| `224AD5` | Fuel temperature | 27 °C | 62.25 °C | 67.5 °C |
| `224AEB` | Motor temperature less than 98 ° C | 18.151855 % | 18.183899 % | Timeout |
| `224AEC` | Motor temperature between 98 ° C and 112 ° C | 81.846619 % | 81.814575 % | 81.816101 % |
| `224AED` | Motor temperature between 113 ° C and 120 ° C | 0 % | 0 % | 0 % |
| `224AEE` | Motor temperature between 121 ° C and 125 ° C | 0 % | 0 % | 0 % |
| `224AEF` | Motor temperature greater than 125 ° C | 0 % | 0 % | 0 % |
| `224AF0` | Temperature less than 80 ° C | 18.476868 % | 18.510437 % | 18.508911 % |
| `224AF4` | Temperature greater than 150 ° C | 0 % | 0 % | 0 % |
| `224AF5` | Gearbox temperature less than 80 ° C | Check sentinel | Check sentinel | Check sentinel |
| `224AF6` | Gearbox temperature between 80 ° C and 109 ° C | 0 % | 0 % | 0 % |
| `224AF7` | Gearbox temperature between 110 ° C and 124 ° C | 0 % | 0 % | 0 % |
| `224AF8` | Gearbox temperature between 125 ° C and 129 ° C | 0 % | 0 % | 0 % |
| `224AF9` | Gearbox temperature greater than 129 ° C | 0 % | 0 % | 0 % |
| `224AFA` | Ambient temperature less than 3 ° C | 0 % | 0 % | 0 % |
| `224AFB` | Ambient temperature between 3 ° C and 19 ° C | 0 % | 0 % | 0 % |
| `224AFC` | Ambient temperature between 20 ° C and 29 ° C | 59.759521 % | 59.78241 % | 59.786987 % |
| `224AFD` | Ambient temperature between 30 ° C and 39 ° C | 40.234375 % | 40.211487 % | 40.205383 % |
| `224AFE` | Ambient temperature greater than 39 ° C | 0.004578 % | 0.004578 % | 0.004578 % |

### DIDs 4Bxx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `224B23` | Misfire detection counter cylinder 1 | 0 | 0 | 0 |
| `224B24` | Misfire detection counter cylinder 2 | 0 | 0 | 0 |
| `224B25` | Misfire detection counter cylinder 3 | 0 | 0 | 0 |
| `224B30` | Misfire detection counter cylinder 4 | 0 | 0 | 0 |
| `224B31` | Misfire detection counter cylinder 5 | 0 | 0 | 0 |
| `224B32` | Misfire detection counter cylinder 6 | 0 | 0 | 0 |
| `224B33` | Misfire detection counter cylinder 7 | NRC 31 | NRC 31 | NRC 31 |
| `224B34` | Misfire detection counter cylinder 8 | NRC 31 | NRC 31 | NRC 31 |
| `224B35` | Misfire detection counter cylinder 9 | NRC 31 | NRC 31 | NRC 31 |
| `224B40` | Misfire detection counter cylinder 10 | NRC 31 | NRC 31 | NRC 31 |
| `224B41` | Misfire detection counter cylinder 11 | NRC 31 | NRC 31 | NRC 31 |
| `224B42` | Misfire detection counter cylinder 12 | NRC 31 | NRC 31 | NRC 31 |
| `224B50` | Cylinder-specific angular acceleration cylinder 1 | -0.25 rad/s² | -0.25 rad/s² | -1.125 rad/s² |
| `224B51` | Cylinder-specific angular acceleration cylinder 2 | -0.75 rad/s² | -1.3125 rad/s² | -2.125 rad/s² |
| `224B52` | Cylinder-specific angular acceleration cylinder 3 | -1.5625 rad/s² | 0.5625 rad/s² | 0.375 rad/s² |
| `224B53` | Cylinder-specific angular acceleration cylinder 4 | -1.125 rad/s² | 2.25 rad/s² | 0.0625 rad/s² |
| `224B54` | Cylinder-specific angular acceleration cylinder 5 | 1.4375 rad/s² | -0.5625 rad/s² | 0.8125 rad/s² |
| `224B55` | Cylinder-specific angular acceleration cylinder 6 | 2.625 rad/s² | -0.625 rad/s² | -0.1875 rad/s² |
| `224B56` | Cylinder-specific angular acceleration cylinder 7 | NRC 31 | NRC 31 | NRC 31 |
| `224B57` | Cylinder-specific angular acceleration cylinder 8 | NRC 31 | NRC 31 | NRC 31 |
| `224B64` | Cylinder-specific angular acceleration cylinder 9 | NRC 31 | NRC 31 | NRC 31 |
| `224B65` | Cylinder-specific angular acceleration cylinder 10 | NRC 31 | NRC 31 | Timeout |
| `224B66` | Cylinder-specific angular acceleration cylinder 11 | NRC 31 | NRC 31 | Timeout |
| `224B67` | Cylinder-specific angular acceleration cylinder 12 | NRC 31 | NRC 31 | NRC 31 |

### DIDs 54xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `22541D` | External charge detected during sleep phase | 0 0/1 | 0 0/1 | 0 0/1 |
| `22541E` | External charging active | 0 0/1 | 0 0/1 | Timeout |
| `225421` | Voltage requirement 12V basis | 14.8 V | 14.8 V | Timeout |
| `225422` | Reference point for the voltage requirement 12V basis | 0 | 0 | 0 |
| `225433` | Oxygen storage capacity of the catalyst 1 bank 1 | 0 mg | 0 mg | 0 mg |
| `225434` | Oxygen storage capacity of catalyst 1 bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `225441` | Lambda offset (sensor 1, bank 2) | NRC 31 | NRC 31 | NRC 31 |
| `225442` | Injection current maximum fuel mass flow injectors | Check sentinel | Check sentinel | Check sentinel |
| `225443` | Information about motoring out | 0 0-n | 0 0-n | 0 0-n |
| `225444` | Soot mass in OPF Bank 1 | 0 g | 0 g | 0 g |
| `225445` | Soot mass in OPF bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `225446` | Adapted ash mass in OPF Bank 1 | 0 g | 0 g | 0 g |
| `225447` | Adapted ash mass in OPF Bank 2 | 0 g | 0 g | 0 g |
| `225448` | Adapted total loading of the OPF Bank 1 | 0 g | 0 g | 0 g |
| `225449` | Adapted total loading of the OPF Bank 2 | 0 g | 0 g | 0 g |
| `225452` | Oil level min recognition last level (flash-resistant) | 99.609375 mm | 99.609375 mm | 99.609375 mm |
| `225457` | Key refill quantity | 12.5 l | 12.5 l | 12.5 l |
| `225458` | Refill quantity for the engine oil | 0 | 0 | 0 |
| `225463` | Low fuel pressure sensor Raw fuel pressure value | 0 hPa | 0 hPa | 0 hPa |
| `225476` | 48V on-board network status | NRC 31 | NRC 31 | NRC 31 |
| `225477` | 48V on-board network status relay | NRC 31 | NRC 31 | NRC 31 |
| `22547A` | State of charge 48V battery | NRC 31 | NRC 31 | Timeout |
| `22547B` | Current battery voltage 48V battery | NRC 31 | NRC 31 | Timeout |
| `22547C` | Current battery current 48V battery | NRC 31 | NRC 31 | NRC 31 |
| `22547E` | 48V electrical system discharge protection | NRC 31 | NRC 31 | NRC 31 |
| `22547F` | 48V on-board network generator current | NRC 31 | NRC 31 | NRC 31 |
| `225480` | 48V electrical system generator voltage | NRC 31 | NRC 31 | Timeout |
| `225481` | 48V on-board power supply, long drive discharge power | NRC 31 | NRC 31 | Timeout |
| `225482` | 48V on-board network discharge power drive medium | NRC 31 | NRC 31 | NRC 31 |
| `225483` | 48V on-board network, short drive discharge power | NRC 31 | NRC 31 | NRC 31 |
| `225484` | 48V on-board power supply, medium charging power | NRC 31 | NRC 31 | Timeout |
| `225485` | 48V on-board power supply, short drive power | NRC 31 | NRC 31 | NRC 31 |
| `225486` | Crankshaft position at the start command | 1.992188 ° KW | 1.992188 ° KW | 1.992188 ° KW |
| `225489` | Extrapolation of the remaining distance of the spark plug set | Withheld | Withheld | Withheld |
| `22548A` | Status generator diagnosis extended | 0 | 0 | 0 |
| `22549E` | Water injection pre-FS metering valve duty cycle | NRC 31 | NRC 31 | NRC 31 |
| `22549F` | Water injection pre-FS engine shut-off valve | NRC 31 | NRC 31 | NRC 31 |
| `2254A0` | Water injection pre-FS vent valve | NRC 31 | NRC 31 | NRC 31 |
| `2254A1` | Water injection pre-FS target water mass flow (sum of the two banks) | NRC 31 | NRC 31 | NRC 31 |
| `2254A2` | Pre-FS water injection Relative water pressure | NRC 31 | NRC 31 | NRC 31 |
| `2254A3` | Water injection Frost counter Water pressure sensor | NRC 31 | NRC 31 | NRC 31 |
| `2254A7` | Water level water control device | NRC 31 | NRC 31 | NRC 31 |
| `2254A8` | Water level Available water control unit | NRC 31 | NRC 31 | NRC 31 |
| `2254B6` | Simulated mean temperature OPF bank 1 | NRC 31 | NRC 31 | NRC 31 |
| `2254B7` | Measured temperature before OPF | NRC 31 | NRC 31 | NRC 31 |
| `2254B8` | Measured temperature according to OPF | NRC 31 | NRC 31 | NRC 31 |
| `2254BF` | Simulated printing according to OPF Bank 1 | NRC 31 | NRC 31 | NRC 31 |
| `2254C0` | Frequency counter actuation of ventilation valve | NRC 31 | NRC 31 | NRC 31 |
| `2254C2` | Frequency counter actuation of engine shut-off valve | NRC 31 | NRC 31 | NRC 31 |
| `2254C4` | Frequency counter actuation of dosing valve 1 | NRC 31 | NRC 31 | NRC 31 |
| `2254C6` | Frequency counter actuation of dosing valve 2 | NRC 31 | NRC 31 | NRC 31 |

### DIDs 55xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `22550B` | Current fuel viscosity | 0.3808 | 0.27445 | 0.26405 |
| `22550D` | Percent alcohol in fuel | NRC 31 | NRC 31 | Timeout |
| `22550E` | Current injection counter reading since the very beginning | Withheld | Withheld | Withheld |
| `22550F` | Shutdown time | 46684 s | 112 s | 112 s |
| `225511` | Air mass flow participating in combustion | 13.9 kg/h | 9.8 kg/h | Timeout |
| `225512` | Ambient temperature | 14 °C | 13.5 °C | 13.5 °C |
| `225513` | Ambient temperature unfiltered | 14 °C | 17.5 °C | 15.5 °C |
| `225514` | Physical raw value ambient temperature | 13.96 °C | 17.46 °C | Timeout |
| `225515` | Measured engine temperature in the first start of the driving cycle, linearized and converted | 21.86 °C | 58.66 °C | Timeout |
| `225516` | Maximum engine temperature that has occurred | 44.56 °C | 100.26 °C | 106.66 °C |
| `225517` | Minimum engine temperature that occurred | 21.86 °C | 58.66 °C | 58.66 °C |
| `225518` | Minimum value raw value of the intake air temperature | 21.06 °C | 22.76 °C | 22.76 °C |
| `225519` | Maximum value Raw value of the intake air temperature | 23.96 °C | 32.36 °C | 36.36 °C |
| `22551A` | Model-calculated maximum intake air temperature | 55.96 °C | 82.76 °C | 85.96 °C |
| `22552E` | Status of frictional connection in monitoring function | 1 0/1 | 1 0/1 | Timeout |
| `225531` | Coordinated target torque on the wheel | Check sentinel | 0 Nm | Timeout |
| `225532` | Translational acceleration | 0.04 m/s² | 0.036 m/s² | 0.03 m/s² |
| `225533` | Acceleration of the secondary axis | 0 m/s² | 0 m/s² | Timeout |
| `225534` | Status emergency running of entire engine | 0 | 0 | Timeout |
| `225536` | Status clutch K0 | NRC 31 | NRC 31 | Timeout |
| `225537` | Speed electric motor | NRC 31 | NRC 31 | NRC 31 |
| `22553A` | Acceleration of the primary axis | 0 m/s² | 0 m/s² | 0 m/s² |
| `22553B` | Target wheel torque from accelerator pedal request | 0 Nm | 0 Nm | -2 Nm |
| `22553C` | Torque limitation status | 0 | 0 | 0 |
| `225541` | Actual gear in the monitoring function from gear sensor | 8 | 8 | 8 |
| `225549` | Voltage additional power storage | 0 V | 0 V | 0 V |
| `22554B` | Irregular burns event counter | 0 | 0 | 0 |
| `225559` | Measured crankcase ventilation pressure | NRC 31 | NRC 31 | NRC 31 |
| `225562` | Setpoint eccentric angle VVT | 16.5 ° | 12.8 ° | 13.4 ° |
| `22556F` | Charge status of additional power storage | 0 % | 0 % | 0 % |
| `225571` | Temperature additional storage tank | -127 °C | -127 °C | -127 °C |
| `225572` | Electricity additional storage | 0 A | 0 A | 0 A |
| `225578` | Factor estimated ZK sooting | 0 | 0 | 0 |
| `225582` | Ash influence bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `225583` | Soot mass particle filter bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `225584` | Sensed differential pressure after the particulate filter bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `225585` | Raw voltage value from ADC Bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `22558B` | Adapted ash mass in the particle filter | NRC 31 | NRC 31 | NRC 31 |
| `22558C` | Adapted total loading of the particle filter | NRC 31 | NRC 31 | NRC 31 |
| `22558E` | Mileage fuel delivery module | Withheld | Withheld | Withheld |
| `22558F` | Operating hours of fuel delivery module | Withheld | Withheld | Timeout |
| `225598` | Adapted ash mass in the particulate filter bank 2 | NRC 31 | NRC 31 | Timeout |
| `225599` | Adapted total loading of the particulate filter bank 2 | NRC 31 | NRC 31 | Timeout |
| `22559C` | Raw value position lower mechanical stop electrical wastegate (WG closed) bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `22559D` | Raw value position upper mechanical stop electrical wastegate (flat share open) bank 2 | NRC 31 | NRC 31 | Timeout |
| `22559F` | Operating status of electrical wastegate bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `2255A4` | Counter estimated burn-free processes of the spark plug soot | 0 | 0 | 0 |
| `2255A5` | Rudimentarily estimated spark plug temperature | Check sentinel | Check sentinel | Timeout |
| `2255C8` | Temperature sensor in front of OPF bank 1 | -0.04 °C | -0.04 °C | -0.04 °C |
| `2255C9` | Voltage raw value temperature sensor in front of OPF bank 1 | 0 mV | 0 mV | 0 mV |
| `2255CB` | Temperature temperature sensor in front of OPF bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `2255CC` | Voltage raw value temperature sensor in front of OPF bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `2255CE` | Temperature sensor behind OPF bank 1 | -0.04 °C | -0.04 °C | -0.04 °C |
| `2255CF` | Voltage raw value temperature sensor behind OPF bank 1 | 0 mV | 0 mV | 0 mV |
| `2255D1` | Temperature sensor behind OPF bank 2 | -0.04 °C | -0.04 °C | -0.04 °C |
| `2255D2` | Voltage raw value temperature sensor behind OPF bank 2 | 0 mV | 0 mV | 0 mV |

### DIDs 56xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `225607` | Actual speed | 0 | 0 | 0 |
| `225608` | Supply voltage | 14.9 V | 15 V | 15.1 V |
| `225609` | Power consumption | Check sentinel | Check sentinel | Check sentinel |
| `22560A` | Temperature on the electronics | 23 °C | 55 °C | 66 °C |
| `225615` | Status learning process misfire detection | 5 | 5 | 5 |
| `225616` | Differential temperature of the respective cooling requirement | -41.3 | -12.74 | -7.12 |
| `225617` | Differential temperature of the respective cooling requirement when switching off | -4.22 | -35.46 | -35.46 |
| `225618` | Filtered fuel flow | 2.31 % | 1.43 % | 1.12 % |
| `225621` | Rail pressure corrected by the learned rail pressure sensor offset | NRC 31 | NRC 31 | NRC 31 |
| `225624` | Current output ignition angles | 4.5 ° KW | 11.25 ° KW | 8.25 ° KW |
| `225626` | Actual value outlet spread bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `225627` | Actual value inlet spread bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `225629` | Mass flow HFM 16-bit size bank 2 | NRC 31 | NRC 31 | Timeout |
| `22562A` | Intake air temperature, linearized and converted, bank 2 | NRC 31 | NRC 31 | Timeout |
| `22562C` | Basic electrical system generator voltage | 15 V | 14.9 V | 14.9 V |
| `22562D` | Basic electrical system generator power | 22 A | 14 A | 13 A |
| `22562E` | Basic electrical system producer status | 0 | 0 | 0 |
| `22562F` | Basic electrical system converter current | 0 A | 0 A | 0 A |
| `225634` | Supply voltage DME | 14940 mV | 14880 mV | 14940 mV |
| `22563B` | Current value stoichiometric ratio | 13.999964 | 13.999964 | 13.999964 |
| `225640` | Actual lambda from probe | 0.991941 | 0.996824 | 0.995603 |
| `225642` | Moment reserve | 2.5 Nm | 2.5 Nm | 2.5 Nm |
| `225643` | Torque of torque adaptation | -6.6 | -4.2 | -3.9 |
| `22564F` | Internal gear (including neutral and reverse) | 0 | 0 | 0 |
| `225652` | Status bit whether IGR high active | NRC 31 | NRC 31 | NRC 31 |
| `225653` | Status bit whether IGR medium is active | NRC 31 | NRC 31 | NRC 31 |
| `225655` | Default generator setpoint voltage (output value) | NRC 31 | NRC 31 | NRC 31 |
| `225656` | Volume flow of fuel | 0.367164 ml/s | 0.26226 ml/s | 0.267028 ml/s |
| `225658` | Filtered rail pressure actual value (absolute pressure) | 13.028 MPa | 12.792 MPa | 13.02 MPa |
| `225665` | Output duty cycle for the controller | 6 % | 6 % | 6 % |
| `2256A5` | Lithium ion starter battery - voltage cell 1 | NRC 31 | NRC 31 | NRC 31 |
| `2256A6` | Lithium ion starter battery - voltage cell 2 | NRC 31 | NRC 31 | NRC 31 |
| `2256A7` | Lithium ion starter battery - voltage cell 3 | NRC 31 | NRC 31 | NRC 31 |
| `2256A8` | Lithium ion starter battery - voltage cell 4 | NRC 31 | NRC 31 | Timeout |
| `2256A9` | Lithium ion starter battery - status symmetrization | 15 | 15 | Timeout |
| `2256AA` | Lithium-ion starter battery - degree of desymmetrization of the memory | Check sentinel | Check sentinel | Check sentinel |
| `2256AB` | Lithium ion starter battery - deep discharge status (with single cell status at LISB) | 0 | 0 | 0 |
| `2256AC` | Lithium ion starter battery - maximum allowable discharge current | 2000 A | 2000 A | Timeout |
| `2256AD` | Lithium ion starter battery - maximum permissible charging current | 200 A | 200 A | Timeout |
| `2256AE` | Lithium ion starter battery - nominal voltage of the storage unit | 14.8 V | 14.8 V | Timeout |
| `2256AF` | Lithium ion starter battery - quality value internal resistance | 0 mOhm | 0 mOhm | 0 mOhm |
| `2256B6` | Average of the pressure sensor values of all existing pressure sensors | Check sentinel | Check sentinel | Check sentinel |
| `2256B8` | Status pressure sensor diagnosis (1: motor is stationary 2: motor in LL 3: motor in VL 0: no dual comparison possible) | 0 | 0 | 0 |
| `2256C1` | Setpoint rail pressure control | 12.998 MPa | 12.998 MPa | 12.998 MPa |
| `2256C2` | Filtered actual rail pressure value from CAN (absolute pressure) | NRC 31 | NRC 31 | NRC 31 |
| `2256D5` | Voltage behind injection / ignition relay | 14.759 V | 14.759 V | 14.786 V |
| `2256D7` | Unfiltered rail pressure actual value (abs.) | 13.016 MPa | 12.812 MPa | 13.208 MPa |
| `2256DA` | Pressure value of the crankcase differential pressure sensor | 0 hPa | 0 hPa | 0 hPa |
| `2256DB` | Crankcase differential pressure sensor voltage | 0 mV | 0 mV | 0 mV |
| `2256DD` | Difference between pressure value sensor and model | 1.210938 hPa | 7.265625 hPa | 6.601562 hPa |
| `2256E0` | Adapted crankcase ventilation pressure | 0 hPa | 0 hPa | 0 hPa |
| `2256E1` | Output duty cycle for the controller | NRC 31 | NRC 31 | NRC 31 |
| `2256ED` | Pole voltage of the storage | 0 V | 0 V | 0 V |
| `2256EE` | Current of memory | 0 A | 0 A | 0 A |
| `2256EF` | Storage tank temperature | -127 °C | -127 °C | -127 °C |
| `2256F0` | SOC of the memory | 0 % | 0 % | 0 % |
| `2256F1` | SOC Quality value of the memory | 0 % | 0 % | 0 % |
| `2256F2` | Cell voltage cell 1 | 0 V | 0 V | 0 V |
| `2256F3` | Cell voltage cell 2 | 0 V | 0 V | 0 V |
| `2256F4` | Cell voltage cell 3 | 0 V | 0 V | 0 V |
| `2256F5` | Cell voltage cell 4 | 0 V | 0 V | 0 V |
| `2256F6` | Cell voltage cell 5 | 0 V | 0 V | Timeout |
| `2256F7` | Cell voltage cell 6 | 0 V | 0 V | 0 V |
| `2256FA` | Maximum permissible vehicle acceleration | 5.534 m/s² | 5.533 m/s² | Timeout |

### DIDs 57xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `225700` | Desired torque transmission input main drive axle without driving dynamics filtering | 0 Nm | 0 Nm | 0 Nm |
| `225705` | Assembly mode currently active | 0 0/1 | 0 0/1 | Timeout |
| `225734` | Status of transmission interventions via CAN | NRC 31 | NRC 31 | NRC 31 |
| `22573A` | Target differential pressure intake manifold | 49.84375 hPa | 49.84375 hPa | Timeout |
| `22573C` | Differential pressure in front of the throttle valve between the start and the end of the dynamic test SSP | 0 hPa | 0 hPa | 0 hPa |
| `22575F` | Relative SOC | 0 | 0 | 0 |
| `225761` | Clutch temperature | 0 | 0 | 0 |
| `22576A` | Raw value position of upper mechanical stop from electrical wastegate (flat share open) | 21.539007 mm | 21.536078 mm | 21.536078 mm |
| `22576B` | Raw value position of the lower mechanical stop from the electrical wastegate (WG closed) | 0.074219 mm | 0.308593 mm | 0.308593 mm |
| `225773` | Ash influence | 0 | 0 | 0 |
| `225774` | Soot mass in the particle filter | NRC 31 | NRC 31 | NRC 31 |
| `225784` | Operating time since the last successful regeneration | Withheld | Withheld | Withheld |
| `225788` | E-fan target speed from WMK | NRC 31 | NRC 31 | NRC 31 |
| `22578C` | Temperature raw value of the intake air temperature sensor 3 | NRC 31 | NRC 31 | NRC 31 |
| `22579B` | Temperature in the particulate filter bank 1 | -273.14 °C | -273.14 °C | -273.14 °C |
| `22579E` | Temperature in the particulate filter bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `2257A0` | Reference torque for misfire detection | 4.859928 % | 3.19977 % | 3.349307 % |
| `2257A1` | Target air mass flow | 13.7 kg/h | 9.8 kg/h | 9.8 kg/h |
| `2257A4` | Total start counter | Withheld | Withheld | Withheld |
| `2257A9` | Raw pressure value pressure sensor gasoline particle filter | Check sentinel | Check sentinel | Check sentinel |
| `2257AE` | Setpoint speed E-fan default WM | 2.343752 % | 0 % | 0 % |
| `2257B5` | Generator speed | 1993 RPM | 1978 RPM | 1996 RPM |
| `2257C3` | Inlet spread | 109.6 ° KW | 109.6 ° KW | 111 ° KW |
| `2257C9` | Raw voltage value of the pressure sensor Otto particle filter from the ADC | 0 mV | 0 mV | 0 mV |
| `2257CA` | Intake manifold pressure measured with pressure sensor on the intake manifold (DS-S) | 961.25 hPa | 961.5625 hPa | 959.84375 hPa |
| `2257D0` | Filtering pressure difference ambient pressure - intake manifold pressure | 53.203125 hPa | 52.929688 hPa | 53.515625 hPa |
| `2257D1` | Pressure at the suction jet pump | 1010.234375 hPa | 1010.234375 hPa | 1010.351562 hPa |
| `2257D2` | Pressure ejector pump raw value | 987.34375 hPa | 988.828125 hPa | 986.171875 hPa |
| `2257E1` | Relative fuel mass | 18.140625 % | 12.984375 % | 13.125 % |
| `2257E3` | Time since the last refueling | Withheld | Withheld | Withheld |
| `2257F0` | Operating status of the electrical wastegate | 2 | 2 | 2 |
| `2257FB` | Duty cycle phaser inlet camshaft bank 1 | 6.298833 % | 6.298833 % | 6.298833 % |

### DIDs 58xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `225805` | Motor temperature, linearized and converted | 45.36 °C | 100.86 °C | 103.56 °C |
| `225807` | Factor from lambda control adaptation for bank 1 | 0.999969 | 1.026825 | 1.024567 |
| `225808` | Lambda integrator bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `225809` | Lambda adaptation total bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `22580A` | Sensor temperature | 5 °C | 5 °C | 5 °C |
| `22580F` | Intake air temperature | 21 °C | 32.25 °C | 36 °C |
| `225813` | Relative air filling | 18 % | 12.75 % | 12.75 % |
| `225816` | Lambda setpoint based on the installation location of the lambda sensor | 1 | 1 | 1 |
| `225818` | Air mass flow | 12 kg/h | 8 kg/h | 8 kg/h |
| `22581A` | Angle inlet valve opens based on LWOT | -12.40625 ° KW | -11.71875 ° KW | -12.375 ° KW |
| `22581B` | Target angle camshaft inlet opens | -12.90625 ° KW | -12.109375 ° KW | -12.109375 ° KW |
| `22581C` | Angle exhaust valve closes based on LWOT | -0.34375 ° KW | -0.1875 ° KW | -0.234375 ° KW |
| `22581D` | Target angle camshaft exhaust closes | 0.796875 ° KW | 0.796875 ° KW | 0.796875 ° KW |
| `22581E` | Intake air temperature, linearized and converted | 21 °C | 32.25 °C | 36 °C |
| `225820` | Status of terminal 15 | 1 0-n | 1 0-n | 1 0-n |
| `225821` | Control unit temperature | 33 °C | 45.75 °C | 49.5 °C |
| `225822` | Oil temperature | 41 °C | 96 °C | 104 °C |
| `225825` | Tension | 40.95 V | 40.95 V | 40.95 V |
| `225826` | Throttle valve angle from potentiometer 1 | 4.34375 % | 3.15625 % | 3.15625 % |
| `225827` | Duty cycle for lambda probe heating | 27.853394 % | 25.430298 % | 24.755859 % |
| `225828` | Duty cycle lambda probe heating bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `225829` | Normalized heating output of the lambda probe behind cat | 0.45 | 0.42 | 0.46 |
| `22582A` | Normalized heating output of the lambda probe behind cat bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `22582B` | Torque consumption of the converter via CAN | 0 % | 0 % | 0 % |
| `22582C` | Lambda probe actual value, corrected for additional amplitude | 0.993408 | 0.996826 | 0.998291 |
| `22582F` | Exhaust gas temperature after catalytic converter from model | 366.46 °C | 427.66 °C | 371.06 °C |
| `225830` | Dynamic value of the LSU | NRC 31 | NRC 31 | NRC 31 |
| `225831` | Dynamic value of LSU bank 2 | NRC 31 | NRC 31 | Timeout |
| `225834` | Ambient pressure from sensor raw value | 1010.273438 hPa | 1010.664062 hPa | Timeout |
| `22583A` | Intake air temperature at start | 23.25 °C | 27 °C | 27 °C |
| `22583B` | Fuel tank level | 46 l | 45 l | 45 l |
| `22583C` | Battery voltage value recorded by the AD converter | NRC 31 | NRC 31 | NRC 31 |
| `22583D` | Operating hours counter | Withheld | Withheld | Withheld |
| `22583F` | Target value for throttle valve angle, based on lower stop | 4.313725 % DK | 3.137255 % DK | 2.745098 % DK |
| `225840` | Throttle angle of the emergency air position | 6.632812 % | 6.632812 % | 6.632812 % |
| `225844` | Chip temperature of the machine | 38 °C | 62 °C | 70 °C |
| `225845` | Heating voltage in front of the catalyst of a broadband lambda probe (ADC value) | 0 V | 0 V | 0 V |
| `225849` | Lambda probe voltage (4.88mV / LSB) behind the catalytic converter | 0.751953 V | 0.776367 V | 0.771484 V |
| `22584A` | Current status of electric machine | 49891 | 49891 | 49891 |
| `22584B` | Lambda probe voltage (4.88mV / LSB) behind catalyst bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `22584C` | Voltage throttle valve potentiometer 2 | 4.299316 V | 4.350586 V | 4.354248 V |
| `22584D` | Mass flow of tank ventilation into the intake manifold | 0.801953 kg/h | 0.769922 kg/h | 0.763281 kg/h |
| `22584E` | Voltage throttle valve potentiometer 1 | 0.699463 V | 0.648193 V | 0.645752 V |
| `22584F` | Environmental condition BNS error | NRC 31 | NRC 31 | NRC 31 |
| `225850` | Signal voltage of the coolant temperature sensor | 2458.2 mV | 654.8 mV | 610.8 mV |
| `225852` | IBS battery power | NRC 31 | NRC 31 | NRC 31 |
| `225853` | IBS battery voltage | NRC 31 | NRC 31 | NRC 31 |
| `225854` | IBS battery temperature | NRC 31 | NRC 31 | Timeout |
| `225866` | Relative level of the engine oil | NRC 31 | NRC 31 | NRC 31 |
| `225868` | Status Stand Consumer Registered Part 1 | NRC 31 | NRC 31 | Timeout |
| `225869` | Status Stand consumer registered part 2 | NRC 31 | NRC 31 | Timeout |
| `22586A` | Current battery voltage | 14900 mV | 14760 mV | 14900 mV |
| `22586B` | Time in which the quiescent current is 80-200 mA | NRC 31 | NRC 31 | NRC 31 |
| `22586C` | Time in which quiescent current is 200-1000 mA | NRC 31 | NRC 31 | NRC 31 |
| `22586D` | Maximum frozen supply voltage | 14.8 V | 14.9 V | 14.9 V |
| `22586E` | Time in which the quiescent current is greater than 1000 mA | NRC 31 | NRC 31 | NRC 31 |
| `22586F` | Oil pressure | 2472 hPa | 2375 hPa | 2729 hPa |
| `225873` | Lambda setpoint based on the installation location of the lambda sensor bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `225876` | Unfiltered high pressure raw value (relative pressure) | NRC 31 | NRC 31 | NRC 31 |
| `225877` | VVT motor rotor angle | 300 ° | 90 ° | 180 ° |
| `22587B` | VVT motor current to be set by the position controller | 4.058838 A | -11.273193 A | 2.355957 A |
| `22587D` | Status zero gear detection | 0 | 0 | 0 |
| `22587E` | Motor temperature reference value from model | 32.16 °C | 57.66 °C | 56.96 °C |
| `22587F` | Duty cycle electric fan | NRC 31 | NRC 31 | NRC 31 |
| `225881` | Actual gear | 0 | 0 | 0 |
| `225882` | Engine starting temperature | 21.86 °C | 58.66 °C | 58.66 °C |
| `225883` | Voltage knock values cylinder 1 | 0.047755 V*ms | 0.032248 V*ms | 0.033956 V*ms |
| `225885` | Voltage knock values cylinder 2 | 0.03097 V*ms | 0.021614 V*ms | 0.025703 V*ms |
| `225886` | Voltage knock values cylinder 3 | 0.036719 V*ms | 0.028378 V*ms | 0.0308 V*ms |
| `225887` | Utilization of the machine | 36.655 | 37.345 | Timeout |
| `225888` | Voltage knock values cylinder 4 | 0.042696 V*ms | 0.034064 V*ms | 0.036552 V*ms |
| `225889` | Lambda actual value | 0.99292 | 0.996338 | Timeout |
| `22588A` | Lambda actual value bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `22588B` | Time since the engine started | 198.55 s | Check sentinel | Timeout |
| `22588C` | Ceramic temperature of the LSU | 719.615625 °C | 720.13125 °C | 720.225 °C |
| `22588F` | Ceramic temperature of LSU bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `225890` | Engine radiator outlet temperature (coolant) | 18 °C | 22.5 °C | Timeout |
| `225891` | Clutch motor torque actual value | 2 Nm | -1.5 Nm | Timeout |
| `225892` | Difference between ambient pressure and brake booster pressure from pressure sensor (raw value) | 0 hPa | 0 hPa | 0 hPa |
| `225894` | Voltage knock values cylinder 5 | 0.030979 V*ms | 0.02464 V*ms | 0.030775 V*ms |
| `225895` | Voltage knock values cylinder 6 | 0.030789 V*ms | 0.028858 V*ms | 0.030514 V*ms |
| `225896` | Exhaust gas temperature behind main catalyst from model | 368.66 °C | 423.46 °C | Timeout |
| `225897` | Exhaust gas temperature behind main catalyst from model bank 2 | NRC 31 | NRC 31 | NRC 31 |
| `225898` | Default machine target voltage | 14.995 V | 14.968 V | 14.969 V |
| `22589A` | Duty cycle zero gear sensor | 50.89 % | 50.52 % | 50.49 % |
| `22589D` | Number of detected VVT position control errors | 0 | 0 | 0 |
| `22589F` | Battery temperature | NRC 31 | NRC 31 | NRC 31 |
| `2258A0` | Discharge during quiescent current violation | NRC 31 | NRC 31 | NRC 31 |
| `2258A2` | Actual value of the eccentric angle VVT | 16.1 ° | 13.5 ° | 12.8 ° |
| `2258A3` | Rel. Eccentric angle on the upper mech. attack | 0.1 ° | 1.6 ° | 1.6 ° |
| `2258A4` | Number of recognized VVT position control error warnings irreversible | 0 | 0 | 0 |
| `2258A5` | Number of detected VVT position control error warnings reversible | 0 | 0 | 0 |
| `2258A6` | Relative eccentric angle without reference to a stop | -238.8 ° | -240.6 ° | -239.7 ° |
| `2258A7` | Shutdown time from relative minute counter until engine start | Withheld | Withheld | Withheld |
| `2258A8` | Rel. Eccentric angle on the lower mech. attack | 0 ° | 0 ° | 0 ° |
| `2258AA` | Adjustment range of the eccentric angle | 255.1 ° | 255.1 ° | 255.1 ° |
| `2258AC` | Terminal voltage of the electric machine | 14.8 V | 14.8 V | 14.9 V |
| `2258AE` | Period duration for mass flow from HFM | NRC 31 | NRC 31 | NRC 31 |
| `2258B7` | Current brake pressure | 0 hPa | 0 hPa | 0 hPa |
| `2258BB` | Electricity for VVT motor | 1.922607 A | 0.012207 A | 7.93457 A |
| `2258BD` | Status error overload VVT1 | 8 | 8 | 8 |
| `2258CB` | Total thermal load VVT | 0 | 0 | 0 |
| `2258D1` | Engine temperature when switched off | 104.56 °C | 58.46 °C | Timeout |
| `2258D2` | Damper setpoint in degrees | 0 | 0 | 0 |
| `2258D3` | Actual damper value in degrees | 0 | 0 | 0 |
| `2258D4` | Start condition for frictional connection fulfilled | 0 | 0 | 0 |
| `2258D9` | Pedometer throttle return spring test | 4 | 4 | 4 |
| `2258DA` | Coordinated moment for filling | 5.078125 % | 3.45459 % | 3.45459 % |
| `2258DC` | Interval counter for emissions-related misfires (0-1000 KW rev. Or 0-500 NW rev.) | 2195 | 243 | 1154 |
| `2258DD` | Boost pressure raw value | 1013.28125 hPa | 1013.203125 hPa | 1012.8125 hPa |
| `2258DE` | Voltage pressure sensor in front of throttle valve | 1.088867 V | 1.083984 V | 1.088867 V |
| `2258E4` | Actual operating mode | 1 | 1 | 1 |
| `2258E5` | Filtered spark burning time cylinder 1 | 2.078 ms | 3.139 ms | 3.405 ms |
| `2258E9` | Supply voltage electr. water pump | NRC 31 | NRC 31 | NRC 31 |
| `2258EA` | Actual speed electr. water pump | NRC 31 | NRC 31 | NRC 31 |
| `2258EC` | Electronics temperature electr. water pump | NRC 31 | NRC 31 | NRC 31 |
| `2258ED` | Current consumption electr. water pump | NRC 31 | NRC 31 | NRC 31 |
| `2258F3` | Unfiltered low pressure raw value | 600 kPa | 600 kPa | 600 kPa |
| `2258F4` | Voltage fuel low pressure sensor in 1 ms grid | NRC 31 | NRC 31 | NRC 31 |
| `2258F6` | Setpoint voltage of the VVT position controller | 2.471094 V | 6.008594 V | 2.939844 V |
| `2258FB` | Delta probe offset master control | 0.000671 | 0.000488 | 0.000488 |

### DIDs 59xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `225902` | Filtered spark burning time cylinder 5 | 3.31 ms | 3.167 ms | Timeout |
| `225903` | Filtered spark burning time cylinder 6 | 3.135 ms | 3.517 ms | 3.517 ms |
| `225909` | Minimum frozen supply voltage | 14.6 V | 14.3 V | Timeout |
| `22590F` | Status of fault memory entry without critical DMF fault | NRC 31 | NRC 31 | NRC 31 |
| `225910` | Set speed of electric water pump | 0 RPM | 0 RPM | Timeout |
| `225911` | Set speed of electric water pump for cooling the electric machine and EME | NRC 31 | NRC 31 | NRC 31 |
| `225916` | Relative state of charge NV battery | NRC 31 | NRC 31 | Timeout |
| `225917` | DC-DC converter status | 15 | 15 | Timeout |
| `225918` | Utilization of the DC-DC converter | Check sentinel | Check sentinel | Check sentinel |
| `225927` | Is position electrical wastegate (0: WG closed, 100 WG open) | 0.78125 % | 0.78125 % | 0.78125 % |
| `225928` | Is position electrical wastegate 2 (0: apartment closed, 100 apartment open) | NRC 31 | NRC 31 | NRC 31 |
| `22592E` | Engine shut-off angle | 217.507324 ° KW | 91.494141 ° KW | Timeout |
| `225938` | Ethanol content - raw value from the sensor | NRC 31 | NRC 31 | NRC 31 |
| `225939` | Ethanol go Ev | NRC 31 | NRC 31 | Timeout |
| `22593B` | Gear sensor error message | 0 | 0 | 0 |
| `225940` | Actual gear information from the gear sensor | 12 | 12 | 12 |
| `225941` | Gear sensor position in X (Beta) direction | 89.1 ° | 89 ° | 89 ° |
| `225942` | Gear sensor position in Y (Beta) direction | 102.2 ° | 101.4 ° | 101.4 ° |
| `225949` | Level of the left half of the tank | 31 l | 30 l | 30 l |
| `22594A` | Level of the right half of the tank | 15.5 l | 15.5 l | 15.5 l |
| `22594B` | Control duty cycle of the fuel pump | 26.11 % | 42.43 % | 45.2 % |
| `22594C` | Fuel temperature (sensor, model or fixed substitute value) | 27.76 °C | 62.26 °C | 71.26 °C |
| `225956` | Differential pressure ejector pump - environment | -23.320312 hPa | -22.03125 hPa | -22.109375 hPa |
| `225958` | Component temperature raw value | 57.76 °C | 109.66 °C | 115.96 °C |
| `225960` | Actual value of stroke adjustment | 0.343 mm | 0.304 mm | 0.282 mm |
| `225981` | Current DC-DC converter | Check sentinel | Check sentinel | Check sentinel |
| `225982` | Control of stand consumers | 0 | 0 | 0 |
| `225986` | Energy status for terminal control | 8 | 8 | 8 |
| `22598A` | Output current of the electric machine | 16.75 A | 14.375 A | 14.5 A |
| `2259A2` | Mileage when installing the current battery | Withheld | Withheld | Withheld |
| `2259A3` | Day of the last battery change | Withheld | Withheld | Withheld |
| `2259A5` | Quality value actual capacity | 11 Ah | 11 Ah | 11 Ah |
| `2259A7` | Terminal voltage | 14.799 V | 14.798 V | 14.823 V |
| `2259A8` | Current temperature memory | 17 °C | 17 °C | Timeout |
| `2259AB` | Quality value of the SOH | 0 % | 0 % | 0 % |
| `2259AC` | Basic on-board network, storage charge status | 71 % | 73 % | 73 % |
| `2259AD` | Basic on-board network Storage state of charge quality value | 2 % | 2 % | 2 % |
| `2259AE` | Internal resistance of the store | 3.08 mOhm | 3.07 mOhm | 3.07 mOhm |
| `2259AF` | Quality value internal resistance | 0 mOhm | 0 mOhm | 0 mOhm |
| `2259B3` | Total discharge of the storage tank | Withheld | Withheld | Withheld |
| `2259B4` | Basic electrical system deep discharge IBS | 0 | 0 | 0 |
| `2259B6` | Total duration of total discharges | Withheld | Withheld | Withheld |
| `2259BD` | Inlet NW: Angular offset fine adaptation | 0 ° KW | 0 ° KW | 0 ° KW |
| `2259BE` | Outlet NW: angular offset fine adaptation | 0 ° KW | -1.252442 ° KW | -1.252442 ° KW |
| `2259BF` | Inlet NW: Angular offset reference adaptation | 2.702637 ° KW | 2.702637 ° KW | 2.702637 ° KW |
| `2259C0` | Outlet NW: Angular offset reference adaptation | 0 ° KW | 0 ° KW | 0 ° KW |
| `2259C2` | Counter angle correction in the event of VVT temperature overload | 0 | 0 | 0 |
| `2259D1` | Maximum speed clutch | 0 RPM | 0 RPM | 0 RPM |
| `2259D4` | Intake air temperature before throttle valve, measured | 22.654688 °C | 53.94375 °C | 60.646875 °C |
| `2259E8` | Medium voltage rail pressure sensor | 1.618675 V | 1.600364 V | 1.636986 V |
| `2259EB` | Vehicle speed on the front or rear axle or in the vehicle&amp;#39;s center of gravity | 0 km/h | 0 km/h | 0 km/h |
| `2259F6` | Minimum, absolute, permitted state of charge of the HV battery | Check sentinel | Check sentinel | Check sentinel |
| `2259FA` | Actual ignition angle | 1.5 ° KW | 10.5 ° KW | 12 ° KW |
| `2259FD` | Target ignition angle from torque intervention | 2.25 ° KW | 9 ° KW | 10.5 ° KW |

### DIDs 63xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `226318` | Actual value of electric fan | 0 % | 0 % | 0 % |
| `22631C` | Control value for electric water pump for LLK cooling bank 2 | NRC 31 | NRC 31 | Timeout |
| `22631D` | Control value electric water pump for 48V component cooling | NRC 31 | NRC 31 | NRC 31 |
| `226320` | Control value DKG shut-off valve | NRC 31 | NRC 31 | NRC 31 |

### DIDs 64xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `2264B5` | Output manipulated variable circulating air valve | 0 % | 0 % | 0 % |

### DIDs 65xx

| Request | Measurement | Earlier MOST | Warm MOST | Warm HSFZ |
| --- | --- | --- | --- | --- |
| `226518` | Setpoint electric fan | 2.34 % | 0 % | 0 % |

## Sources

These are SupraLink scanner observations from a single vehicle. Measurement names and reference conversions use The SECRET Ingredient! [B58 enhanced](https://thesecretingredient.neocities.org/bmw/dme/b58/) and [G29/J29 standard OBD](https://thesecretingredient.neocities.org/bmw/obd/g29/) references. The [PT-CAN mapping](https://thesecretingredient.neocities.org/bmw/can/g29/) is a separate reference. The [scanner decoder](../../installer/cmd/scanner/catalog.go) shows the length checks, presence flags and scaling logic. Values are rounded for display.

[Back to the summary](#b58-dme-scan-catalog) · [Run the scanner](../SCANNER.md)
