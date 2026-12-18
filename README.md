# HaulPod: Modular Drive Pod for Power-Assisted Trolleys

**HaulPod** is a low-cost, non-destructive, clamp-on electric drive module that converts standard manual folding platform trolleys into power-assisted carts—without drilling, welding, or permanent frame modifications.

Built around a **775 12V 110 RPM planetary gear DC motor**, a **BTS7960 43 A H-bridge driver**, and a **dual-ESP32 bi-directional ESP-NOW** architecture, HaulPod combines proportional wireless speed control with live battery and load telemetry on an integrated handle OLED and a read-only local Wi-Fi web dashboard.

> **Achievement:** 4th Place Overall — University Engineering Showcase (December 10–11, 2026)  
> **Prototype v1 Status:** ~7 kg module weight · 80 kg design working load (tested on a 6 m ceramic track up to **120 kg**; **150 kg** is the v2 Standard design target)

---

## Demo Video

[![HAULPOD Demo Video](https://img.youtube.com/vi/1I2mnlgz9PM/maxresdefault.jpg)](https://youtu.be/1I2mnlgz9PM)

---

## Key Features

- **100% Non-Destructive & Reversible Mounting:** Clamps onto existing steel trolley frame rails using two Aluminum Extrusion 2020 bars and four 3D-printed C-clamps (`M8×50` bolts, swivel pads, and nylock nuts), paired with a V-groove Velcro Remote Handle on the push bar.
- **High-Torque Planetary Drive:** Uses a **775 DC Motor (12 V, 110 RPM, Planetary Gearbox)** driving a 4-inch fixed rubber fifth wheel (`~1.73 km/h` / `0.48 m/s` average at `80 kg` in `NORMAL` mode vs. `2 km/h` target).
- **Vertical Die-Spring Suspension:** Four `M8×100` threaded guide rods and four `60 mm` vertical compression die springs keep downward contact on the drive wheel across minor floor height variations.
- **Zero-Router Wireless Control (ESP-NOW):** Two ESP32 boards exchange `2.4 GHz` ESP-NOW packets directly (`25 Hz` commands, `5 Hz` telemetry) with no router, internet access, or smartphone required for driving.
- **Dual Telemetry Interfaces (OLED + Local Web UI):**
  - **1.3-inch I2C OLED (Remote Handle):** Displays estimated battery (`%`), pack voltage (`V`), current (`A`), mode/speed, and link/overload status.
  - **Read-Only Wi-Fi Web UI (`R-10`):** Drive Pod hosts a password-protected local AP (`"HAULPOD"`) that serves live telemetry (`~250 ms` polling) with **CSV export**. It cannot drive the motor (reset endpoint only clears statistics).
- **Soft-Start PWM & Multi-Layer Protection:** Ramps PWM smoothly (`~0.84 s` up, `~0.34 s` down) to suppress start-up inrush spikes, paired with a `300 ms` link-loss fail-safe, `≥ 400 ms` neutral interlock, firmware current/low-voltage checks, a `15 A` automotive blade fuse, and a `3S 20 A` BMS.

---

## System Architecture

```text
+-----------------------------------+         ESP-NOW (2.4 GHz)        +-----------------------------------+       Wi-Fi AP "HAULPOD"
|           REMOTE HANDLE           | <==============================> |      DRIVE POD (MASTER CTRL)      |  -->  (Password-Protected)
|             ESP32 #1              |  25 Hz Cmd  /  5 Hz Telemetry    |             ESP32 #2              |       Read-Only Web UI
|  2-Axis Joystick + 1.3" I2C OLED  |      (unencrypted in v1)         |   100 Hz Loop + 300 ms Fail-Safe  |       + CSV Export (~4 Hz)
+-----------------------------------+                                  +-----------------+-----------------+
                                                                                         |
                                                                           V, I (ADC)    |    PWM 20 kHz (RPWM/LPWM)
                                                                                         |
+-------------------+     +-------------------+     +-----------------------+     +------v------------+     +-------------------------------+
|   Battery Pack    | --> |   Switch & Fuse   | --> |   Current & Voltage   | --> |  BTS7960 Driver   | --> |       Motor & Drive Wheel     |
| 3S6P 12Ah 20A BMS |     | KCD4 16A + 15A    |     | ACS712 20A + V-Div    |     | 43 A H-Bridge     |     | 775 12V 110RPM Planetary + 4" |
| (~133 Wh, 11.1 V) |     | Automotive Blade  |     | Supply-Side Sensing   |     | EN Pin Pull-Down  |     | Fixed Rubber Fifth Wheel      |
+-------------------+     +-------------------+     +-----------------------+     +-------------------+     +-------------------------------+
```

1. **Proportional Input & Mode Selection:** `ESP32 #1` samples the 2-axis analog joystick (`12-bit ADC` with deadzone) and mode button (`NORMAL = 100%`, `SLOW = 50%` command scale), sending control packets at `25 Hz` (`40 ms`).
2. **Deterministic Soft-Start Loop:** `ESP32 #2` runs a `100 Hz` (`10 ms`) control loop outputting a `20 kHz` PWM carrier to the BTS7960 driver (`MAX_PWM_PERCENT = 100`), ramping full scale up in `~0.84 s` and down in `~0.34 s`.
3. **Multi-Layer Safety Logic:** Disables the driver (`EN` pin) if no valid packet arrives for `> 300 ms`, enforces neutral interlock (`≥ 400 ms`) after boot or link recovery, monitors pack current and voltage in firmware, and relies on a physical `15 A` blade fuse and `3S 20 A` BMS.

### Active Firmware Parameters (v1 — PWM 100% Build)

| Parameter | Value in v1 Code |
| :--- | :--- |
| **Pod Control Loop** | `100 Hz` (`10 ms`) |
| **Remote Command TX Rate** | `25 Hz` (`40 ms`) |
| **PWM Carrier Frequency** | `20 kHz` (`10-bit`: `NORMAL` up to `1023`, `SLOW` up to `511`) |
| **Pod PWM Limit** | `MAX_PWM_PERCENT = 100` (`NORMAL = 100%`, `SLOW = 50%`) |
| **Throttle Ramp (Full Scale)** | `~0.84 s` up / `~0.34 s` down |
| **Pod Link-Loss Fail-Safe (`R-04`)** | Disable driver (`EN`) after `> 300 ms` without valid packet |
| **Remote Missing-ACK Action** | Throttle `0` after `300 ms`; link-lost screen after `1.5 s` |
| **Neutral Interlock (`R-05`)** | Joystick neutral required `≥ 400 ms` after boot or link recovery |
| **Telemetry Rates** | `5 Hz` to Remote OLED; `~250 ms` polling on Web UI |
| **Overcurrent Logic (`R-09`)** | Warning `> 10 A`; trip `> 12 A` for `> 0.5 s` or `> 18 A` *(untested under load)* |
| **Low-Voltage Cutoff (`R-14`)** | Active in code: `3S` pack `< 9.0 V` for `> 2 s` *(threshold test pending)* |

---

## Hardware Bill of Materials (BOM) & Prototype Cost

| Subsystem | Components & Specifications | Actual Cost (IDR) | Share |
| :--- | :--- | ---: | ---: |
| **Drive / Propulsion** | **775 DC Motor (12 V, 110 RPM, Planetary Gearbox)**, 4-inch fixed rubber wheel with custom hub, 4 × `M8×100` guide rods, 4 × `60 mm` die springs | Rp 548,102 | 28.8% |
| **Frame & Mounting** | Aluminum Extrusion 2020 bars, 4 × 3D-printed C-clamps (`M8×50` bolts, swivel pads, nylock nuts), L-brackets | Rp 370,530 | 19.5% |
| **Power (Main Pack)** | `3S6P` 18650 Li-ion pack (`12 Ah`, `11.1 V` nominal, `~133 Wh`), `3S 20 A` BMS, `15 A` automotive blade fuse, `KCD4 16 A` rocker switch, `5 V` buck converter | Rp 343,258 | 18.0% |
| **Control & Telemetry** | 2 × ESP32 Type-C (`ESP32 #1` Remote, `ESP32 #2` Pod), BTS7960 43 A H-bridge, ACS712 20 A current sensor, `0–25 V` voltage divider, 2-axis joystick + mode button, `1.3"` I2C OLED | Rp 266,404 | 14.0% |
| **3D-Printed Enclosures** | Final PETG/PLA Drive Pod, battery box, and L-shaped Remote Handle housings | Rp 181,070 | 9.5% |
| **Wiring & Connectors** | XT60, Wago, JST, screw terminals, cables | Rp 76,880 | 4.0% |
| **Core Hardware Subtotal** | *Complete v1 prototype bill of materials* | **Rp 1,786,244** | **93.9%** |
| **R&D & Showcase** | Early print iterations (`Rp 31,500`) + exhibition materials (`Rp 85,000`) | Rp 116,500 | 6.1% |
| **Total Project Spend** | *Actual recorded project expenditure* | **Rp 1,902,744** | **100.0%** |

> *Remote Handle Power (separate from main pack):* Dedicated `3.7 V` 18650 Li-ion cell with an `MT3608` `5 V` boost converter.

---

## Mechanical & Control Design Highlights

- **Center Fifth-Wheel Geometry:** Mounting the 4-inch drive wheel near the longitudinal center under the trolley deck aligns it close to the trolley's turning pivot, reducing lateral tire scrubbing during turns.
- **Planetary Gearbox Torque Matching:** Pairing the `775 12 V` motor with a `110 RPM` planetary gearbox delivers estimated starting torque sufficient for an `80 kg` flat-floor load (`~2.6 N·m` required at the wheel per team model) without permanent modifications to the trolley's stock wheels.
- **Inrush Suppression:** Instant full-duty switching risks tripping the `15 A` fuse or `20 A` BMS. Soft-start ramping (`~0.84 s` up, `~0.34 s` down) kept every matched start-up peak well below `15 A` during v1 trials.

---

## Performance & Validation Metrics (Prototype v1)

**Test Protocol:** Evaluated on a **6 m flat ceramic tile track** across 7 payloads (**0, 20, 40, 60, 80, 100, and 120 kg**; 3 stopwatch runs per load = **21 timed runs**) in `NORMAL` mode (`MAX_PWM_PERCENT = 100`), with the operator only steering. Electrical telemetry analysis uses **17 matched recordings** (maximum stopwatch vs. motor-command duration mismatch `0.644 s`); 4 records with `> 10 s` timing mismatch are separated out and noted below. *(Initial proposal specified 10 m / 30 runs at 50–80 kg; v1 evaluation was adapted to the 6 m indoor track.)*

### Requirements & Verification Status

| ID / Metric | Evaluation Criterion | v1 Result / Status |
| :--- | :--- | :--- |
| **R-01 · Traction & Load** | Up to `80 kg` over `6 m` without slip or trip (`≥ 90%`) | **15/15 runs** (`0–80 kg`) completed without slip or trip; `100` & `120 kg` also ran without reported slip/stall |
| **R-02 · Speed** | `~2 km/h` target on flat floor (`NORMAL`, PWM `100%`) | **`1.73 km/h` (`0.48 m/s`)** avg at `80 kg` (`86.5%` of target; range `1.56–1.84 km/h` across `0–120 kg`) |
| **R-03 · Inrush Current** | Start-up peak `< 15 A` (`≥ 95%` at working load) | **17/17 matched logs `< 15 A`** (max **`5.99 A`** at `20 kg`); **`5/5`** at `60 & 80 kg` (max **`3.89 A`**) |
| **R-04 · Link-Loss Fail-Safe** | Driver cut after `> 300 ms` without valid packet | **Motor cuts off; trolley coasts** *(no active brake; stopping time & distance unmeasured)* |
| **R-05 · Neutral Interlock** | Hold still until neutral `≥ 400 ms` after boot/recovery | **Implemented** *(verified via code inspection)* |
| **R-06 · Telemetry Accuracy** | `MAPE ≤ 5%` for `V` and `A` vs. reference meters (`T-05`) | **Planned / Not yet tested** *(pending clamp meter & multimeter calibration run)* |
| **R-07 · Reversible Mount** | No drilling or welding; removable clamp-on kit | **Demonstrated** on a `300 kg`-rated Krisbow manual trolley |
| **R-08 · Battery Session** | `≥ 2 hours` intermittent working session (`T-06`) | **~2 hours observed** during test session with pauses (OLED voltage-based estimate: **`75% → 65%`**; not a continuous discharge test) |
| **R-09 · Layered Overcurrent** | `15 A` fuse, `20 A` BMS, FW trip `> 12 A` (`> 0.5 s`) / `> 18 A` | **Implemented in code & HW** *(load trip test not yet performed)* |
| **R-10 · Local Web UI** | Read-only telemetry + password-protected AP | **Verified working** (AP `"HAULPOD"`, CSV export, stats reset only) |
| **R-14 · Low-Voltage Cutoff** | Active `3S` protection at `< 9.0 V` for `> 2 s` | **Active in firmware** *(cutoff threshold response test pending)* |

### Summary by Payload (`6 m` Ceramic Track, `PWM 100%`)

Speed averages all **3 stopwatch runs** per load (`21` total). Electrical columns average the **matched telemetry records** (`n_elec`, `17` total).

| Payload | `n_elec` | Avg Speed (`km/h`) | Avg Speed (`m/s`) | Avg Current (`A`) | Avg Power (`W`) | Avg Energy (`Wh`/run) | Max 1 s Peak (`A`) |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **0 kg** | 2 | 1.801 | 0.500 | 1.169 | 13.61 | 0.04436 | 3.47 |
| **20 kg** | 3 | 1.836 | 0.510 | 1.306 | 15.08 | 0.04983 | 5.99 |
| **40 kg** | 2 | 1.634 | 0.454 | 0.926 | 10.69 | 0.03779 | 2.55 |
| **60 kg** | 3 | 1.743 | 0.484 | 1.041 | 11.99 | 0.04228 | 3.23 |
| **80 kg** | 2 | **1.729** | **0.480** | **1.403** | **16.14** | **0.05589** | **3.89** |
| **100 kg** | 3 | 1.653 | 0.459 | 2.005 | 22.84 | 0.08481 | 4.35 |
| **120 kg** | 2 | 1.558 | 0.433 | 2.148 | 24.41 | 0.09335 | 4.06 |

> **Data Audit Note:** Four telemetry files (`01` @ 0 kg, `07` @ 40 kg, `13` @ 80 kg, and `19` @ 120 kg) showed `> 10 s` mismatch between stopwatch time and Pod motor-command duration and were excluded from electrical averages. File `19` (`120 kg`, `3.973 s` command log vs. `14.68 s` stopwatch) recorded a `6.87 A` 1-second peak—still well below `15 A`.

### Firmware PWM Limit Comparison (`80 kg` Payload, `6 m` Track)

An earlier firmware build capped duty cycle at `60%` even at full joystick deflection. Raising `MAX_PWM_PERCENT` to `100%` and retesting cut travel time by **8.96 s** and increased average speed by **+72.1%**:

| Pod PWM Limit | Payload | Timed Runs | Avg Time (`s`) | Avg Speed (`km/h`) |
| :--- | :---: | :---: | :---: | :---: |
| **60%** *(legacy build)* | `80 kg` | 1 | `21.50 s` | `1.005 km/h` (`0.28 m/s`) |
| **100%** *(current v1)* | `80 kg` | 3 | `12.54 s` | `1.729 km/h` (`0.48 m/s`) |

*(Battery state and track variation between sessions may also contribute to the measured difference.)*

---

## Known Limitations & v2/v3 Roadmap

### Known v1 Limitations & Exhibition Findings (Dec 10–11, 2026)

- **No Active Braking:** When the remote disconnects or powers off, drive torque cuts out via the `300 ms` Pod timer, but momentum causes the trolley to coast. Stopping time and distance have not yet been measured.
- **`R-11` · Wireless Pairing & Security (Partial):** Remote uses a fixed destination `RECEIVER_MAC`, and the Pod records the last valid sender MAC (forcing neutral re-confirmation if the sender changes). However, v1 does **not** lock a Pod to a single paired remote, lacks ESP-NOW encryption, and lacks anti-replay protection.
- **`R-12` · Protruding Aluminum Rails (Open):** The `60 cm` Alu 2020 profiles protrude slightly past the trolley deck edges with exposed corners. v2 requires cutting bars to trolley width, adding end caps, and chamfering edges.
- **`R-13` · Remote Ergonomics (Open):** Judges and visitors flagged the L-shaped remote housing as uncomfortable for one-handed grip. A redesigned enclosure (`94 × 95 × 110 mm` CAD) with `n ≥ 5` user testing is planned.
- **Unverified Surface & Hardware Limits:** Testing on rough concrete/asphalt, die-spring preload force, BTS7960 thermal rise, sensor `MAPE` (`R-06`), overcurrent trip (`R-09`), and low-voltage cutoff (`R-14`) remain pending.
- **Remote Cell Brownout:** A depleted `3.7 V` remote cell caused a display reboot after extended testing (independent of the main `3S6P` Drive Pod pack).

### Planned Roadmap *(Design Targets)*

| Version | Target Payload | Key Upgrades |
| :--- | :--- | :--- |
| **v2 Standard** | **`150 kg`** *(flat)* | `6S 22.2 V` pack, `~190 rpm` output, `≥ 8 N·m` peak torque, wheel-release (freewheel) lever, two-way MAC lock + encrypted ESP-NOW (`R-11`), trimmed rails + end caps (`R-12`), ergonomic remote (`R-13`) |
| **v3 Heavy-Duty** | **`300 kg`** | `≥ 14 N·m` peak torque, active brake, metal mounting clamps (`3%` slope requires `~254 W` wheel power per team model) |

---

## Exhibition Poster

![HAULPOD Exhibition Poster](Assets/HaulPod_Poster.png)

---

## Repository Structure

```text
Haulpod-Motorized-Trolley-Assist/
├── Assets/                          # Logo, showcase poster, wiring diagrams, and prototype photos
│   ├── haulpod_logo.png
│   └── HaulPod_Poster.png
├── Docs/                            # Defense presentation, datasheet, BOM, and test logs
├── Firmware_src/
│   ├── Haulpod_DrivePod/            # Drive Pod ESP32 firmware (ESP-NOW RX, PWM ramp, fail-safe, Web UI)
│   └── Haulpod_RemoteHandle/        # Remote Handle ESP32 firmware (joystick, ESP-NOW TX, OLED UI)
├── Hardware_Design/
│   ├── PCB_Schematics_EasyEDA/      # Custom PCB schematics & layout files (EasyEDA)
│   └── 3D_Printed_Enclosures_STL/   # 3D-printed STL files (C-clamps, enclosures, motor mount)
├── .gitignore
└── README.md
```

### Quick Firmware Setup

1. Open `Firmware_src/Haulpod_DrivePod` and `Firmware_src/Haulpod_RemoteHandle` in **PlatformIO** or **Arduino IDE** (ESP32 board package).
2. Read the Drive Pod ESP32 MAC address and set `RECEIVER_MAC` in the Remote Handle sketch so commands route to the intended unit. *(Note: in v1, the Pod remembers the last valid sender MAC and requests neutral confirmation on sender change; strict two-way MAC locking, encryption, and anti-replay are scheduled for v2 under `R-11`.)*
3. Confirm `MAX_PWM_PERCENT` (`100` for current v1 tests), `ACS712` zero-current offset, and voltage divider calibration constants before running under load.
4. Connect to the local Wi-Fi AP `"HAULPOD"` (password set in Drive Pod firmware) to view read-only live telemetry and download CSV logs.

---

## Team & Course Information

- **Team:** Group 5
- **Course:** System & Project Engineering — `LA40` — Odd Semester 2026–2027
- **Supervisor:** John Reigton Hartono
- **Authors:**
  - **Nicholas Laurensius Halim** (`2802428072`) — System Architecture, Firmware & Telemetry, 3D CAD Design, PCB Schematics & Layout, Electrical Wiring, Mechanical Assembly, Load Validation
  - **Henry Ersinalsal Ginting** (`2802459645`) — PCB Schematics & Layout, Mechanical Assembly, Firmware & Telemetry, Load Validation
  - **Michael Awada** (`2802459613`) — 3D Printing, Firmware & Telemetry
