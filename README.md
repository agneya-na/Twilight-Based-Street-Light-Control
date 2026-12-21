## Twilight-Based Street Light Controller

An offline street-light controller that calculates local civil-twilight boundaries from the calendar date and configured geographical coordinates, then uses an RTC and relay interface to control a lamp.

> **Project status:** This README distinguishes the documented circuit design and software method from hardware behaviour that has not yet been validated. The supplied project report leaves several assembly, wiring, firmware and test details unconfirmed; they are identified below rather than presented as completed results.

## 1. Project Overview

Conventional automatic street-lighting systems often use ambient-light sensors or fixed schedules. An ambient-light sensor can respond to nearby light sources and local environmental conditions. A fixed schedule does not automatically follow seasonal changes in day length.

Twilight 3.0 uses a different control input: calculated solar civil twilight. The documented system consists of:

- An **Arduino Nano based on the ATmega328P** for the solar-time calculation and relay-control logic.
- A **standalone DS1307 real-time clock (RTC)** for calendar date and time.
- Configurable latitude, longitude and UTC offset values stored in firmware.
- A transistor-based relay driver and an **SRD-05VDC-SL-C** relay for the load interface.
- A regulated 5 V supply for the low-voltage electronics.

The controller calculates the morning and evening civil-twilight boundaries for the current date. The documented control rule switches the lamp OFF after morning civil dawn and ON at evening civil dusk. The calculation does not require an LDR, internet connection or live weather information.

The report describes the method and schematic. It does not provide completed measurements proving the accuracy of the installed hardware or the end-to-end switching performance.

## 2. System Architecture

The design is divided into five hardware stages. The solar calculation is a firmware function rather than a separate hardware stage.

| Stage | Subsystem | Documented function |
|---|---|---|
| 1 | Power supply | Steps 220 V AC down through a transformer, rectifies and filters the low-voltage AC, and regulates it to +5 V DC. |
| 2 | Logic controller | Arduino Nano reads the RTC, calculates twilight and controls the relay-driver input. |
| 3 | Real-time clock | DS1307, 32.768 kHz crystal and CR2032 backup cell provide calendar timekeeping. |
| 4 | Relay driver | PN2222A transistor switches the relay coil; a 1N4007 is used as the flyback diode. |
| 5 | AC load switching | SRD-05VDC-SL-C relay contacts provide the load-switching interface. |

### Functional sequence

1. The DS1307 supplies the current date and time to the Arduino Nano over I²C.
2. The firmware combines the date with the configured latitude, longitude and UTC offset.
3. The firmware calculates the local solar-noon time and the morning and evening civil-twilight boundaries.
4. The current local time is compared with those boundaries.
5. The Arduino output drives the PN2222A relay stage, which controls the relay coil.
6. The relay contacts switch the external lamp circuit.

## 3. Civil-Twilight Convention

Civil twilight is conventionally associated with the Sun's centre being **6° below the geometric horizon**. In solar-zenith notation, this corresponds to:

\[
Z = 90^\circ + 6^\circ = 96^\circ
\]

The two relevant events are:

- **Morning civil dawn:** the Sun reaches the 96° zenith angle while rising. This is the documented lamp-OFF boundary.
- **Evening civil dusk:** the Sun reaches the 96° zenith angle while descending. This is the documented lamp-ON boundary.

Civil-twilight times describe a geometric solar condition. Actual outdoor illumination can also depend on atmospheric conditions, terrain, nearby structures and local obstructions; those effects are not measured by this controller.

## 4. Solar-Time Calculation

The project report documents a simplified fractional-year method based on NOAA's general solar-position equations. It calculates the Equation of Time, solar declination, hour angle, local solar noon, dawn and dusk. This is **not described as a full high-precision NOAA Solar Position Algorithm (SPA) implementation**.

### 4.1 Inputs and sign conventions

| Symbol | Meaning | Convention |
|---|---|---|
| \(N\) | Day number in the year | January 1 = 1 |
| \(Y\) | Number of days in the year | 365 or 366, as appropriate to the calendar year |
| \(\phi\) | Latitude | Positive north; negative south |
| \(\lambda\) | Longitude | Positive east; negative west |
| \(T\) | UTC offset | Hours added to UTC for the configured local standard time |
| \(Z\) | Solar zenith angle | 96° for civil twilight |
| \(\gamma\) | Fractional-year angle | Radians |
| \(\delta\) | Solar declination | Radians |
| \(\omega\) | Hour angle | Calculated in radians, then converted to degrees for time calculations |
| \(E\) | Equation of Time | Minutes |

Trigonometric functions use radians. The longitude term uses degrees, and the hour angle must be converted to degrees before applying the four-minutes-per-degree time conversion.

### 4.2 Step 1 — Fractional year

\[
\gamma = \frac{2\pi}{Y}(N-1)
\]

The year length \(Y\) is 365 or 366 according to the calendar year.

### 4.3 Step 2 — Equation of Time

\[
\begin{aligned}
E = 229.18(&0.000075 + 0.001868\cos\gamma\\
&-0.032077\sin\gamma\\
&-0.014615\cos(2\gamma)\\
&-0.040849\sin(2\gamma))
\end{aligned}
\]

The result is in minutes.

### 4.4 Step 3 — Solar declination

\[
\begin{aligned}
\delta ={}& 0.006918 - 0.399912\cos\gamma\\
&+ 0.070257\sin\gamma\\
&- 0.006758\cos(2\gamma)\\
&+ 0.000907\sin(2\gamma)\\
&- 0.002697\cos(3\gamma)\\
&+ 0.00148\sin(3\gamma)
\end{aligned}
\]

The result is in radians.

### 4.5 Step 4 — Hour angle at civil twilight

\[
\omega = \cos^{-1}\left(
\frac{\cos Z-\sin\phi\sin\delta}
{\cos\phi\cos\delta}
\right)
\]

Convert the result to degrees:

\[
\omega_{deg}=\omega\times\frac{180}{\pi}
\]

The inverse-cosine input must lie between -1 and +1. The supplied report does not specify the exact firmware response when it lies outside this range; that behaviour must not be assumed.

### 4.6 Step 5 — Local solar noon and twilight boundaries

Local solar noon, expressed as minutes after local midnight, is:

\[
t_{noon}=720-4\lambda-E+60T
\]

Morning civil dawn:

\[
t_{dawn}=t_{noon}-4\omega_{deg}
\]

Evening civil dusk:

\[
t_{dusk}=t_{noon}+4\omega_{deg}
\]

The resulting times are in minutes after local midnight. The firmware must compare them with the RTC time using a consistent local-time convention.

## 5. Numerical Trace Documented for New Delhi

The project report includes a worked calculation for **April 21, day number 111**, using the following reference inputs:

| Parameter | Value |
|---|---:|
| Latitude | 28.6139° N |
| Longitude | 77.2090° E |
| UTC offset | +5.5 hours (IST) |
| Civil-twilight zenith | 96° |
| Day number | 111 |
| Fractional-year angle | Approximately 1.89356 rad |
| Equation of Time | Approximately +1.217 minutes |
| Solar declination | Approximately 0.20219 rad (11.5845°) |
| Hour angle | Approximately 103.496° |
| Local solar noon | Approximately 739.95 minutes (12:20 IST) |

The resulting boundaries are:

| Event | Minutes after local midnight | Approximate local time | Documented action |
|---|---:|---:|---|
| Morning civil dawn | 325.96 min | 05:26 IST | Relay OFF |
| Evening civil dusk | 1153.93 min | 19:14 IST | Relay ON |

These are calculated values from the equations and inputs above, rounded to the nearest minute. They are not presented as measurements from a field test. The day number and year length must be consistent when reproducing the trace; day 111 corresponds to April 21 in a non-leap year.

## 6. Control Logic

For a valid date and a day for which both twilight boundaries can be calculated, the report documents this rule:

\[
\text{Lamp ON if }t\geq t_{dusk}\quad\text{or}\quad t<t_{dawn}
\]

\[
\text{Lamp OFF otherwise}
\]

Here, \(t\) is the current local time expressed in minutes after local midnight. The first condition handles the evening and the second handles the period after midnight before morning dawn.

The report does not establish how the firmware handles an invalid RTC reading, a missing RTC, an invalid inverse-cosine input, or a date/location where both twilight crossings are not available. Those cases require code inspection and testing before fail-safe behaviour can be claimed.

## 7. Hardware Design

### 7.1 Stage 1 — Power supply

The schematic documents the following supply chain:

1. Mains input at connector J1.
2. Transformer T1, rated 220 V to 9 V, 3 VA.
3. Full-wave bridge rectifier made from four discrete 1N4007 diodes (D2–D5).
4. C6, 1000 µF / 25 V, as the rectifier-output filter capacitor.
5. U1, LM7805, to provide the regulated +5 V rail.
6. C5, 10 µF / 25 V, and C3, 100 nF, at the regulator output.

The KiCad `PWR_FLAG` symbols shown in the schematic are electrical-rule-check markers, not physical components.

**Safety note:** The schematic does not show an on-board fuse, varistor or disconnect. The report states that mains-connected operation requires external fuse or MCB protection and supervision. The presence of a transformer in the schematic must not be treated as proof that a physical assembly is safe; isolation, ratings, creepage/clearance, enclosure, wiring and protective devices must be checked on the actual hardware before any mains connection.

### 7.2 Stage 2 — Arduino Nano and I²C interface

The controller is an Arduino Nano based on the ATmega328P.

The documented connections are:

- The Nano is powered through its +5 V pin from the regulated rail.
- VIN and 3V3 are unused in the documented schematic.
- A4 is used for SDA and A5 for SCL.
- R1 and R3 are 4.7 kΩ pull-up resistors from SDA and SCL to +5 V.
- Digital pin D2 drives the relay-driver input net through R4 and Q1.

The Arduino output does not drive the relay coil directly; the PN2222A transistor stage is used between the control pin and relay coil.

### 7.3 Stage 3 — Bare DS1307 RTC

The RTC is shown as a standalone DS1307+ DIP-8 integrated circuit rather than a prefabricated RTC breakout module.

| RTC connection/component | Documented arrangement |
|---|---|
| U2 | DS1307+ DIP-8 |
| VCC, pin 8 | +5 V |
| VBAT, pin 3 | CR2032 backup cell BT1 |
| X1 and X2 | 32.768 kHz crystal Y1 connected across the oscillator pins |
| SDA and SCL | Shared I²C bus with the Nano |
| C2 | 100 nF supply bypass capacitor |
| SQW/OUT, pin 7 | Unconnected in the schematic |

The backup cell is intended to maintain RTC timekeeping when the main supply is absent. Actual time retention depends on correct battery polarity, battery condition, wiring and RTC operation. The supplied report does not contain a completed power-removal/time-retention test result.

### 7.4 Stage 4 — Relay driver

The relay driver uses:

- Q1: PN2222A NPN transistor.
- R4: 1 kΩ base resistor.
- D1: 1N4007 flyback diode.
- K1: SRD-05VDC-SL-C relay.

The documented transistor connections are:

- Arduino D2 drives the transistor base through R4.
- Q1 emitter (pin 1, as identified in the report) connects to GND.
- Q1 collector connects to one relay-coil terminal.
- The other relay-coil terminal connects to +5 V.
- D1 is connected across the coil, with its cathode on the +5 V side.

The report estimates base current as:

\[
I_B\approx\frac{5-0.7}{1\,000}=4.3\text{ mA}
\]

This is a nominal calculation based on the stated 5 V drive and 0.7 V base-emitter assumption, not a measured current.

### 7.5 Stage 5 — Relay contacts and load interface

The documented relay is an SRD-05VDC-SL-C with the following pin assignments in the project report:

| Relay pin | Function |
|---|---|
| 1 | COM |
| 2 and 5 | Coil |
| 3 | NO |
| 4 | NC |

J5 is the three-pin AC load-switching terminal. The report identifies the intended lamp wiring as Live → COM, lamp → NO, and Neutral directly to the lamp, but explicitly marks this wiring for confirmation. Therefore, the actual terminal wiring must be checked on the assembled hardware before it is described as verified.

If the lamp is connected through NO, a de-energised relay leaves the lamp OFF. If it is connected through NC, the de-energised state is the opposite. Relay contact ratings and actual load compatibility must be verified against the lamp and installation.

### 7.6 Mechanical features

The full-system schematic includes four M3 mounting holes, labelled H1–H4.

## 8. Component List

| Reference | Component/value | Documented role |
|---|---|---|
| A1 | Arduino Nano (ATmega328P) | Solar calculation and relay control |
| U1 | LM7805 | Regulates the supply to +5 V |
| U2 | DS1307+ DIP-8 | Real-time clock/calendar |
| Q1 | PN2222A | Relay-coil transistor driver |
| K1 | SRD-05VDC-SL-C | Load-switching relay |
| D1 | 1N4007 | Relay-coil flyback diode |
| D2–D5 | Four 1N4007 diodes | Full-wave bridge rectifier |
| T1 | 220 V to 9 V, 3 VA transformer | Supply transformer |
| C2 | 100 nF | DS1307 supply bypass |
| C3 | 100 nF | +5 V output capacitor |
| C5 | 10 µF, 25 V | +5 V output capacitor |
| C6 | 1000 µF, 25 V | Rectifier-output filter capacitor |
| R1, R3 | 4.7 kΩ each | I²C SDA/SCL pull-ups |
| R4 | 1 kΩ | Q1 base resistor |
| Y1 | 32.768 kHz crystal | DS1307 timekeeping crystal |
| BT1 | CR2032 | RTC backup cell |
| J1 | Mains terminal | AC input connection |
| J5 | Three-pin AC LOAD SW terminal | Relay contact/load connection |
| H1–H4 | Four M3 mounting holes | Mechanical mounting |

## 9. Serial Monitor Interface

The supplied Serial Monitor output shows the firmware identification/status text and these command labels:

```text
Twilight 3.0 | Delhi IST | ? SET ON OFF AUTO
Commands: ?  |  SET YYYY-MM-DD HH:MM:SS  |  ON  |  OFF  |  AUTO
```

The commands shown in that output are:

| Command | Purpose indicated by the firmware interface |
|---|---|
| `?` | Display command/help information |
| `SET YYYY-MM-DD HH:MM:SS` | Supply a date and time to the RTC setup routine |
| `ON` | Request manual ON mode |
| `OFF` | Request manual OFF mode |
| `AUTO` | Select automatic mode |

The supplied log also contains repeated messages of this form:

```text
RTC STOPPED - send SET | mode AUTO | BULB OFF
```

This confirms that the firmware displayed an RTC-stopped diagnostic and reported AUTO mode with the bulb OFF at those moments. It does **not**, by itself, identify the root cause. Battery condition, polarity, RTC oscillator status, I²C wiring, RTC initialisation and firmware checks need to be examined. The report does not specify the serial baud rate; the Serial Monitor must be configured to match the `Serial.begin(...)` value in the actual sketch.

The report describes the DS1307 backup-cell arrangement, but it does not include a completed test proving that the clock retains time after main-power removal. Do not describe set-once time retention as validated until that test has been performed and recorded.

## 10. Configuration

The documented New Delhi reference coordinates and time offset are:

```cpp
Latitude:  28.6139 degrees north
Longitude: 77.2090 degrees east
UTC offset: +5.5 hours
```

The report says that latitude, longitude and time-zone values are stored in firmware. It also flags confirmation that the firmware contains the same New Delhi values as a pending item. Check the actual sketch before treating these values as the currently compiled configuration.

When configuring another location:

1. Set latitude using the north-positive/south-negative convention.
2. Set longitude using the east-positive/west-negative convention.
3. Set the applicable UTC offset in hours.
4. Ensure that the calendar day number and year length (365 or 366) are calculated consistently.
5. Confirm that the firmware uses the same units and sign conventions as the equations in this README.

The documented timezone input is a fixed UTC offset. Automatic daylight-saving-time rule handling is not specified.

## 11. Known Limitations and Items Requiring Confirmation

The project report explicitly leaves several implementation details open. They should remain open until checked against the source code or physical circuit.

| Item | What is documented | What still needs confirmation |
|---|---|---|
| Location configuration | New Delhi coordinates and UTC+5.5 are used in the worked example. | Whether the same values are present in the compiled firmware. |
| Invalid hour-angle input | The hour angle is calculated using inverse cosine. | Exact firmware response when the `acos()` input is outside [-1, +1]. |
| Invalid/missing RTC | The DS1307 supplies the time to the controller. | Exact firmware response when the RTC is not found or its data is invalid. |
| Power-on relay state | D2 controls the relay driver. | The report does not confirm that setup code drives D2 LOW before normal operation. |
| Relay state during reset | No Q1 base pull-down is shown. | With D2 high-impedance during reset/boot, the relay state is not hardware-defined by the documented circuit. |
| Watchdog/brown-out response | Not established in the report. | Whether either feature is enabled and how it behaves. |
| Lamp terminal wiring | COM, NO and NC pin assignments are given. | Actual J5 Live/Neutral/lamp wiring is marked for confirmation. |
| RTC backup operation | CR2032 is connected to DS1307 VBAT in the schematic. | Actual battery health and measured time retention. |
| Physical build status | The report describes the circuit and lists the design stages. | Which stages have been assembled on perfboard and which have been tested. |
| Validation | Test methods are listed. | Measured results are not supplied in the report. |
| High-latitude/polar dates | The calculation requires a valid inverse-cosine argument. | No special polar-day/polar-night or missing-crossing behaviour is documented. |
| Daylight-saving time | A fixed time-zone offset is an input. | Automatic DST transitions are not specified. |

### Reported debugging observations

The project notes supplied during documentation describe an intermittent short between the LM7805 input and ground on the physical perfboard, and occasional failure of the microcontroller to recognise the DS1307 on I²C. These are recorded as debugging observations, not as resolved faults or validated test results. The Serial Monitor's `RTC STOPPED` message is also present in the supplied output.

## 12. Validation Status

The project report lists the following validation activities, but its result fields are left as TODO/not recorded. No successful result should be inferred from the presence of a test procedure.

| Test area | Test described in the report | Result status in supplied report |
|---|---|---|
| Solar calculation | Compare calculated dawn/dusk with an independent solar-position reference for selected dates and locations. | Result not recorded |
| Clock and calendar | Check RTC date/time, calendar rollover and time retention with the main supply absent. | Result not recorded |
| Power stage | Measure regulated output and record circuit condition. | Result not recorded |
| Relay driver | Apply logic states and observe coil/contact state with a low-voltage load. | Result not recorded |
| Fault response | Check invalid RTC data and out-of-range twilight calculations. | Result not recorded |
| System integration | Observe relay transitions against calculated dawn/dusk using a low-voltage dummy load. | Result not recorded |

Before claiming the controller is fully operational, record the actual measurements and outcomes for these tests. In particular, verify the RTC backup-time test, relay state on boot/reset, invalid-time handling, and twilight calculations against an independent reference.

## 13. Electrical Safety

The design includes a transformer and a relay intended to separate the low-voltage control side from the mains-side relay contacts. However, the schematic does not show an on-board fuse, varistor or disconnect, and the project report states that mains-connected operation requires external fuse or MCB protection and supervision.

- Do not connect or probe the mains side while the circuit is energised.
- Use appropriate external overcurrent protection and a properly enclosed mains section.
- Verify transformer, relay-contact and wiring ratings for the actual load.
- Verify insulation, spacing, strain relief and protective enclosure on the physical assembly.
- Perform initial relay and control testing with a low-voltage dummy load, not an exposed mains lamp circuit.
- Have mains-side construction and testing checked by a suitably qualified person.

The schematic alone is not evidence that a physical board is safe for mains operation.

## 14. Repository Structure

The repository screenshot shows the KiCad design directory, the main firmware sketch, a separate relay-check sketch, and this README. A clean layout that preserves those files while keeping the main Arduino sketch easy to open is:

```text
Twilight-3.0/
├── KiCad/
│   ├── Twilight.kicad_sym
│   ├── Twilight_Street_Light.kicad_pcb
│   ├── Twilight_Street_Light.kicad_pro
│   ├── Twilight_Street_Light.kicad_sch
│   └── sym-lib-table
├── firmware/
│   └── firmware.ino
├── tests/
│   └── relay_check/
│       └── relay_check.ino
└── README.md
```

**File-organisation notes:**

- Keep `README.md` at the repository root so GitHub displays it on the project front page.
- Keep the KiCad project files together in `KiCad/`. Open `Twilight_Street_Light.kicad_pro` in KiCad.
- Move the current root-level `firmware.ino` into `firmware/firmware.ino`. The sketch directory and primary `.ino` filename match, which makes the sketch straightforward to open in Arduino IDE.
- Rename `relay_checkk/` to `tests/relay_check/` and `relay_checkk.ino` to `relay_check.ino`. This makes it clear that this is a separate test sketch, not the main controller firmware.
- Do not combine `relay_check.ino` and `firmware.ino` into one Arduino sketch. Upload the relay-check sketch only when intentionally testing the relay hardware; upload the main firmware for normal controller operation.

## 15. References

The project report lists the following technical references and component documentation:

1. NOAA Global Monitoring Laboratory, *General Solar Position Calculations*.
2. U.S. Naval Observatory, *Rise, Set, and Twilight Definitions*.
3. Jean Meeus, *Astronomical Algorithms*.
4. Analog Devices, *DS1307 Serial, I²C Real-Time Clock* data sheet.
5. Texas Instruments, *LM340/LM7805 Voltage Regulator* data sheet.
6. Microchip Technology, *ATmega328P* data sheet.
7. SRD-05VDC-SL-C relay data sheet.
8. PN2222A NPN transistor data sheet.

---

**Twilight 3.0 — A calendar- and location-based approach to autonomous street-light control.**

