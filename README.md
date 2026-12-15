<picture>
  <source media="(prefers-color-scheme: dark)" srcset="Assets/haulpod_logo_white.png">
  <source media="(prefers-color-scheme: light)" srcset="Assets/haulpod_logo_black.png">
  <img alt="HAULPOD Logo" src="Assets/HaulPod_Logo.png" width="260">
</picture>

# HaulPod: Modular Drive Pod for Power-Assisted Trolleys

**HaulPod** is a low-cost, non-destructive, clamp-on electric drive module that converts standard manual folding platform trolleys into power-assisted carts—without drilling, welding, or permanent frame modifications.

Built around a **775 12V 110 RPM planetary gear DC motor**, a **BTS7960 43 A H-bridge driver**, and a **dual-ESP32 bi-directional ESP-NOW** architecture, HaulPod combines proportional wireless speed control with real-time battery and load telemetry on an integrated OLED handle display.

> **Achievement:** 4th Place Overall — University Engineering Showcase (December 2026), validated with payloads up to **150 kg**.

---

## Demo Video

[![HAULPOD Demo Video](https://img.youtube.com/vi/1I2mnlgz9PM/maxresdefault.jpg)](https://youtu.be/1I2mnlgz9PM)

---

## Key Features

- **100% Non-Destructive & Reversible Mounting:** Clamps onto existing steel trolley frame rails using an Aluminum Extrusion 2020 sub-frame and four 3D-printed C-clamps (`M8×50` bolts & swivel pads), paired with a V-groove Velcro Remote Handle on the push bar.
- **High-Torque Planetary Drive:** Uses a **775 DC Motor (12V, 110 RPM, Planetary Gearbox)** driving a 4-inch fixed rubber fifth wheel to deliver smooth walking-assist propulsion (`~2 km/h`) for heavy loads.
- **Vertical Die-Spring Suspension:** Four `M8×100` threaded guide rods and four `60 mm` vertical compression die springs maintain continuous downward normal force on the drive wheel across minor floor irregularities.
- **Zero-Router Wireless Control (ESP-NOW):** Two ESP32 boards communicate bi-directionally over `2.4 GHz` ESP-NOW with ultra-low latency—requiring no Wi-Fi router, internet access, or smartphone.
- **Real-Time On-Handle Telemetry:** A `1.3-inch` I2C OLED display on the Remote Handle streams live battery percentage (`%`), pack voltage (`V`), current draw (`A`), speed (`%`), and connection/overload alerts.
- **Soft-Start PWM & Fail-Safe Protection:** Gradual PWM duty-cycle ramping (`1–2 s`) suppresses start-up inrush current below the `15 A` blade fuse and `20 A` BMS cutoff, while an automatic timeout cuts PWM to `0%` if wireless packets drop.

---

## System Architecture

```text
+-----------------------------------+         ESP-NOW (2.4 GHz)        +-----------------------------------+
|           REMOTE HANDLE           | <==============================> |      DRIVE POD (MASTER CTRL)      |
|             ESP32 #1              |     Commands  /  Telemetry       |             ESP32 #2              |
|  2-Axis Joystick + 1.3" I2C OLED  |                                  |  Soft-Start PWM + Fail-Safe Loop  |
+-----------------------------------+                                  +-----------------+-----------------+
                                                                                         |
                                                                           V, I (ADC)    |    PWM (RPWM/LPWM)
                                                                                         |
+-------------------+     +-------------------+     +-----------------------+     +------v------------+     +-------------------------------+
|   Battery Pack    | --> |   Switch & Fuse   | --> |   Current & Voltage   | --> |  BTS7960 Driver   | --> |       Motor & Drive Wheel     |
| 3S6P 12Ah 20A BMS |     | KCD4 + 15A Blade  |     | ACS712 20A + V-Div    |     | 43 A H-Bridge     |     | 775 12V 110RPM Planetary + 4" |
+-------------------+     +-------------------+     +-----------------------+     +-------------------+     +-------------------------------+
```

1. **Proportional Input & Mode Selection:** `ESP32 #1` reads the 2-axis analog joystick (`12-bit ADC` with center deadzone filtering) and mode push-button (`Normal 100%` vs. `Slow 50%` speed cap), transmitting command structs via ESP-NOW.
2. **Soft-Start PWM Ramping:** `ESP32 #2` runs a deterministic control loop that ramps `RPWM` / `LPWM` duty cycles smoothly over `1–2 s`, preventing motor stall/inrush spikes and wheel slip.
3. **Multi-Layer Protection:** Combines software link-loss fail-safe (`0%` PWM cutoff on signal timeout) and current/voltage monitoring with hardware `15 A` blade fuse and `3S 20 A` BMS protection.

---

## Hardware Bill of Materials (BOM)

| Subsystem | Components & Specifications |
| :--- | :--- |
| **Microcontrollers** | 2 × ESP32 Type-C (`ESP32 #1` Remote Handle, `ESP32 #2` Drive Pod Master Controller) |
| **Motor & Driver** | **775 DC Motor (12V, 110 RPM, Planetary Gearbox)**, BTS7960 43 A H-bridge motor driver |
| **Sensors & Input** | 2-axis analog joystick with integrated mode push-button, ACS712 20 A Hall-effect current sensor, DC voltage divider module |
| **User Interface** | 1.3-inch I2C OLED display (integrated into Remote Handle) |
| **Main Power (Drive Pod)** | 3S6P 18650 Li-ion pack (`12 Ah`; `11.1 V` nominal / `12.6 V` full) with `3S 20 A` BMS, KCD4 main rocker switch (`16 A / 30 A`), `15 A` automotive blade fuse, `5 V` step-down buck converter |
| **Remote Power** | Dedicated `3.7 V` 18650 Li-ion cell + MT3608 `5 V` step-up boost converter |
| **Mechanical & Frame** | 4-inch fixed rubber drive wheel with custom hub, Aluminum Extrusion 2020 frame, 4 × 3D-printed C-clamps (`M8×50` bolts & swivel pads), 4 × L-brackets, 4 × `M8×100` threaded guide rods, 4 × `60 mm` vertical die springs, 3D-printed Drive Pod & L-shaped Remote Handle enclosures |

---

## Mechanical & Control Design Highlights

- **Center Fifth-Wheel Geometry:** Positioning the 4-inch drive wheel near the longitudinal center under the trolley deck aligns it close to the trolley's natural turning pivot, minimizing lateral tire scrubbing during turns.
- **Planetary Gearbox Torque Matching:** Pairing the high-output **775 12V DC motor** with a **110 RPM planetary gearbox** provides high starting torque to overcome rolling resistance under heavy loads while matching a natural walking speed of `~2 km/h` (`0.55–0.60 m/s`).
- **Inrush Current Limiting:** Instant full-duty switching on a high-torque 775 DC motor can spike current beyond the `15 A` fuse or trip the `20 A` BMS. The firmware ramps PWM duty cycle smoothly from `0%` to target speed over `1–2 seconds` on every start and acceleration step.

---

## Performance & Validation Metrics

| Parameter | Target / Specification | Validation Result |
| :--- | :--- | :--- |
| **Operating Environment** | Flat indoor flooring | Validated on ceramic tile & smooth concrete |
| **Recommended Payload** | `50 kg – 80 kg` | Validated up to **`150 kg`** peak showcase load |
| **Nominal Assist Speed** | `~2 km/h` (`0.55 – 0.60 m/s`) | Matches natural operator walking pace |
| **Inrush Current Safety** | Peak start-up current `< 15 A` | Achieved in `≥ 95%` of trials (`N = 30` runs across 50, 65, and 80 kg) |
| **Telemetry Accuracy** | `MAPE ≤ 5%` (`V` & `A`) | Verified against reference clamp meter & multimeter |
| **Traction Reliability** | Slip-free over `10 m` course | Achieved in `≥ 90%` of flat-surface test runs |

---

## Exhibition Poster

![HAULPOD Exhibition Poster](Assets/HaulPod_poster.png)

---

## Repository Structure

```text
Haulpod-Motorized-Trolley-Assist/
├── Assets/                          # Logo, showcase poster, wiring diagrams, and prototype photos
│   ├── haulpod_logo.png
│   └── haulpod_poster.jpg
├── Docs/                            # Showcase presentation, Engineering Corner datasheet, and BOM
├── Firmware_src/
│   ├── Haulpod_DrivePod/            # Drive Pod ESP32 firmware (ESP-NOW RX, soft-start PWM, fail-safe)
│   └── Haulpod_RemoteHandle/        # Remote Handle ESP32 firmware (joystick, ESP-NOW TX, OLED UI)
├── Hardware_Design/
│   ├── PCB_Schematics_EasyEDA/      # Custom PCB schematics & layout files (EasyEDA)
│   └── 3D_Printed_Enclosures_STL/   # 3D-printed STL files (C-clamps, enclosures, motor mount)
├── .gitignore
└── README.md
```

### Quick Firmware Setup

1. Open `Firmware_src/Haulpod_DrivePod` and `Firmware_src/Haulpod_RemoteHandle` in **PlatformIO** or **Arduino IDE** (ESP32 board package).
2. Read the MAC addresses of both ESP32 boards and update the peer MAC array in each firmware sketch so bi-directional ESP-NOW pairing binds automatically on boot.
3. Verify the `ACS712` zero-current offset and voltage divider calibration constants before running under load.

---

## Team & Course Information

- **Course:** System & Project Engineering — `LA40` — Odd Semester 2026–2027
- **Supervisor:** John Reigton Hartono
- **Authors:**
  - **Nicholas Laurensius Halim** (`2802428072`) — System Architecture, 3D CAD Design, PCB Schematics & Layout, Load Validation
  - **Henry Ersinalsal Ginting** (`2802459645`) — 3D Printing, Mechanical Assembly, Firmware & Telemetry
  - **Michael Awada** (`2802459613`) — 3D Printing, Electrical Wiring, Firmware & Telemetry
