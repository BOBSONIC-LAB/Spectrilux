# Spectrilux — Open-Source Film Scanning & Multigrade Enlarger LED Head + Wireless Spectrometer Probe

**[Polska wersja (README_PL.md)](README_PL.md)**

> **Status:** Hardware verified & functional (`V26-0526` / `V3-1026`). Firmware **v2.9-rc1** (release candidate — core LED control, high-frequency PWM, 4-channel spectral sweep, 0.1% live RGB white calibration, CIE 1931 gamut analysis, and wireless ESP-NOW communication are working; automated 35mm film-transport mechanics are under active development).

> **Live Interactive UI Simulator:** [Try Spectrilux V26-0526 TFT Menu in your browser](https://bobsonic-lab.github.io/Spectrilux/simulator/) *(UI preview only — uses simulated data, may contain bugs, and does not replace the actual development/test firmware; see [`docs/simulator/README.md`](docs/simulator/README.md)).*

![Spectrilux Head & Spectrometer Probe](docs/images/spectrilux-hero.jpg)
*More PCB photos, TFT UI screenshots, and Arduino IDE settings: [`docs/images/`](docs/images/)*

---

## Overview

**Spectrilux** is a two-device Open Source Hardware system designed for analog film digitization (C-41, E-6, B&W) and darkroom Multigrade printing:

1. **Head (`head/`) — Spectrilux V26-0526** *(OSHWA UID: Pending)*  
   High-CRI RGBW LED light source driven by an `ESP32-S3-WROOM-1U-N16R2` with a 2.4" `ST7789` color TFT display (switchable EN/PL UI), rotary encoder control, 11-bit high-frequency flicker-free PWM (`30–38 kHz`), `TMP302` hardware thermal protection, and onboard `TMC2209` / `DRV8220` / shutter trigger interfaces for automated film scanning.
2. **Probe (`probe/`) — Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026** *(OSHWA UID: Pending)*  
   Battery-powered wireless spectrometer probe built around an `ESP32-S3-WROOM-1U-N16R2` and an ams OSRAM `AS7343L-DLGM` **13-channel optical spectral sensor** (`11 VIS + NIR + Clear`, plus flicker detection), communicating with the Head via `ESP-NOW` for closed-loop white-point calibration (including direct optical neutralization of the orange C-41 film base) and CIE 1931 gamut measurement.

---

## Key Specifications

| Parameter | Head (`Spectrilux V26-0526`) | Probe (`Spectrilux Spectroscope V3-1026`) |
| :--- | :--- | :--- |
| **Directory / OSHWA UID** | [`head/`](head/) — `Pending` | [`probe/`](probe/) — `Pending` |
| **MCU** | `ESP32-S3-WROOM-1U-N16R2` (16 MB Flash, 2 MB QSPI PSRAM) | `ESP32-S3-WROOM-1U-N16R2` (16 MB Flash, 2 MB QSPI PSRAM) |
| **Light Source / Sensor** | `54× Bridgelux Thrive 5700K` (high-CRI white) + `48× RGB 3535` LEDs | ams OSRAM `AS7343L-DLGM` (13 optical channels: 11 VIS + NIR + Clear + flicker; pin-to-pin compatible with `TCS34488` with firmware changes) |
| **LED Dimming & Control** | 11-bit PWM (`30–38 kHz`, 100 Hz step), per-channel ceiling `10–100%` (1% step), `0.1%` live white calibration | Auto-gain `AGAIN` (`0.5×–64×`), `120.1 ms` 3-cycle SMUX integration, dark-frame subtraction |
| **Calibration & Modes** | 9 RGB white profiles (`D50`, `D55`, `D65`, `D75`, `3200K`, `2856K`, `Illum. E`, `C-41`, `RGB Balance`) × 10 power tiers (`10–100%`), Multigrade B&W table | Closed-loop CIE 1931 `x, y` & RGB-balance convergence, 4-channel `R/G/B/W` linearity & spectrum sweep |
| **UI & Feedback** | 2.4" `ST7789` TFT (`320×240`, live EN/PL UI), rotary encoder + `SW1`/`SW2` | `12× GL2121RGB01H-T` (WS2812-compatible, SMD 2020) status ring, `DRV8601` haptic driver, single-button power & trigger (Opt A touch / Opt B tactile) |
| **Power & Protection** | 12 V DC input (`min. 5 A`), `TMP302` thermal lockout, `UCC27624` gate drivers, `SMF15A` TVS | USB-C + Li-Po charger (`BQ24073` + external `10 kΩ` NTC), fuel gauge (`BQ27621`), `1.8 V` LDO (`LP5912`) + `PCA9306` I²C level shifter |
| **Motion / Aux I/O** | `TMC2209` UART stepper driver (StallGuard), `DRV8220` DC driver, camera shutter output, `IO1`/`IO8` aux PWM | Wireless `ESP-NOW` (channel 1, protocol `0xAA`, 215-byte packed telemetry) |
| **PCB** | 6-layer, `1.0 mm`, `100 × 100 mm`, 398 PCB components | 6-layer, `0.8 mm`, `39 × 63 mm`, Via-in-Pad (Epoxy Filled & Capped), 94–97 populated components (100 PCB pads) |

---

## Repository Structure

```text
Spectrilux/
├── LICENSE                         # Licensing overview (EN)
├── LICENSE_SUMMARY_PL.md           # Licensing overview (PL)
├── LICENSE-CERN-OHL-S-v2.txt       # Full hardware license text
├── LICENSE-GPLv3.txt               # Full firmware license text
├── LICENSE-CC-BY-SA-4.0.txt        # Full documentation license text
├── BRAND_AND_COPYRIGHT.md          # Copyrighted logos, artwork & project names (All Rights Reserved)
├── NOTICE                          # Monorepo source location & attribution notice
├── README.md                       # Project documentation (EN)
├── README_PL.md                    # Project documentation (PL)
├── head/                           # OSHWA Certification #1 — Spectrilux V26-0526
│   ├── NOTICE
│   ├── hardware/                   # EasyEDA sources, schematic PDF, BOM (+ Accessories), PCB_FAB_NOTES.md, HARDWARE_LICENSE.md
│   └── firmware/                   # ESP32-S3 Head firmware (Spectrilux_V26-0526/Spectrilux_V26-0526.ino, GPLv3)
├── probe/                          # OSHWA Certification #2 — Spectrilux Spectroscope V3-1026
│   ├── NOTICE
│   ├── hardware/                   # EasyEDA sources, schematic PDF, BOM (+ Accessories), PCB_FAB_NOTES.md, HARDWARE_LICENSE.md
│   └── firmware/                   # ESP32-S3 Probe firmware (Spectrilux_Spectroscope_V3-1026/Spectrilux_Spectroscope_V3-1026.ino, GPLv3)
├── docs/                           # DOCS_FLASHING.md, DOCS_FLASHING_PL.md, DOCS_LICENSE.md, images/, simulator/
└── assets/branding/                # Excluded copyrighted logos & PCB artwork (All Rights Reserved)
```

---

## Getting Started

### 1. Hardware, PCB Fabrication & BOM
Editable EasyEDA design sources, PDF schematics, verified JLCPCB fabrication notes, and complete Bills of Materials (PCB + Off-Board Accessories) are located in [`head/hardware/`](head/hardware/) and [`probe/hardware/`](probe/hardware/):

* **Head PCB & Assembly Notes:** [`head/hardware/PCB_FAB_NOTES.md`](head/hardware/PCB_FAB_NOTES.md)
* **Probe PCB & Assembly Notes (Via-in-Pad & NTC requirements):** [`probe/hardware/PCB_FAB_NOTES.md`](probe/hardware/PCB_FAB_NOTES.md)

*Note on fabrication files:* To encourage genuine open-source collaboration and discourage turnkey commercial cloning with protected artwork, ready-to-manufacture PCBA Gerber/PnP bundles are intentionally not pre-packaged here. Anyone building the hardware can export fabrication files directly from the provided editable CAD sources — always source components from the provided `BOM_*.xlsx` / `.csv` files rather than auto-exported CAD lists. Commercial producers must remove copyrighted logos, decorative artwork, and author/project origin identifiers per [`BRAND_AND_COPYRIGHT.md`](BRAND_AND_COPYRIGHT.md) before fabrication.

### 2. Firmware Compilation & Flashing (Arduino IDE / PlatformIO)
Both devices use `ESP32-S3-WROOM-1U-N16R2` (**Board:** `ESP32S3 Dev Module`, **Flash:** `16MB`, **PSRAM:** `QSPI PSRAM`, **Core:** `arduino-esp32` 2.x, 3.x, or 4.x).

* **Step-by-Step Flashing Guide (EN):** [`docs/DOCS_FLASHING.md`](docs/DOCS_FLASHING.md)
* **Head (`head/firmware/Spectrilux_V26-0526/Spectrilux_V26-0526.ino`):**
  * Required libraries: `Adafruit GFX Library`, `Adafruit ST7735 and ST7789 Library`, `AnimatedGIF`.
  * Flashing: External 3.3 V USB–UART converter (`TX`, `RX`, `DTR`, `RTS`, `GND`) with power selection jumper `SJ1` set per [`docs/DOCS_FLASHING.md`](docs/DOCS_FLASHING.md).
  * UI Language & Boot Splash: Supports both **English** (default) and **Polish**, switchable live in **Window 4 (`4. PWR / CONFIG` → `UI LANGUAGE`)** and saved in NVS. Compiles cleanly without external logo files (displays the GPLv3 text splash screen automatically). For commercial forks, set `#define OFFICIAL_BOBSONIC_BUILD 0`.
* **Probe (`probe/firmware/Spectrilux_Spectroscope_V3-1026/Spectrilux_Spectroscope_V3-1026.ino`):**
  * Required libraries: `Adafruit NeoPixel`.
  * Flashing: Directly via onboard USB-C (`USB1`) — `SW1` must remain held (or temporarily bridged) during upload; see [`docs/DOCS_FLASHING.md`](docs/DOCS_FLASHING.md).
  * Pairing & Branding: Automatic dynamic unicast pairing over `ESP-NOW` channel 1 (no hardcoded MAC addresses). For commercial forks, set `#define OFFICIAL_BOBSONIC_BUILD 0`.

---

## Support, Community & Contact

* **Bug reports & technical questions:** Open a GitHub Issue in this repository.
* **Author & Official Kits / Commercial Licensing:** Szymon Soboń — **Bobsonic Lab / Bobsonic Photo-Lab** (`bobsonic.lab@gmail.com`).
* **Support the project:** [Buy a coffee for BOBSONIC LAB on buycoffee.to](https://buycoffee.to/bobsoniclab)

<a href="https://buycoffee.to/bobsoniclab" target="_blank"><img src="https://buycoffee.to/static/img/share/share-button-primary--pl.png" width="292" height="76" alt="Buy a coffee for BOBSONIC LAB on buycoffee.to"></a>

---

## License

**Copyright © 2026 Szymon Soboń — Bobsonic Lab / Bobsonic Photo-Lab**

| Scope | License / Rights | Full Text / Policy |
| :--- | :--- | :--- |
| **Firmware** (`head/firmware/`, `probe/firmware/`) | **GNU GPLv3** + Section 7(b), 7(c), 7(e) | [`LICENSE-GPLv3.txt`](LICENSE-GPLv3.txt) |
| **Hardware** (`head/hardware/`, `probe/hardware/`) | **CERN-OHL-S v2** (Strongly Reciprocal) | [`LICENSE-CERN-OHL-S-v2.txt`](LICENSE-CERN-OHL-S-v2.txt) |
| **Documentation & Media** (`docs/`, guides, charts, photos) | **CC BY-SA 4.0** *(excludes logos & brand artwork)* | [`LICENSE-CC-BY-SA-4.0.txt`](LICENSE-CC-BY-SA-4.0.txt) |
| **Logos, Artwork & Project Names** (`Bobsonic Lab`, `Bobsonic Photo-Lab`, `Spectrilux V26-0526`, `Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026`, PCB/UI graphics) | **Copyright © All Rights Reserved** | [`BRAND_AND_COPYRIGHT.md`](BRAND_AND_COPYRIGHT.md) |

See [`LICENSE`](LICENSE), [`head/NOTICE`](head/NOTICE), [`probe/NOTICE`](probe/NOTICE), and [`BRAND_AND_COPYRIGHT.md`](BRAND_AND_COPYRIGHT.md) for full attribution and commercial derivative requirements.