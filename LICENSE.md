# Licensing Overview — Spectrilux Monorepo

**Copyright © 2026 Szymon Soboń — Bobsonic Lab / Bobsonic Photo-Lab**

This monorepo contains two Open Source Hardware devices certified together as the **Spectrilux** system under **OSHWA UID [`PL000031`](https://certification.oshwa.org/pl000031.html)**:
- **Head (`head/`):** Spectrilux V26-0526 *(OSHWA UID: `PL000031` — certified system)*
- **Probe (`probe/`):** Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026 *(OSHWA UID: `PL000031` — certified system)*

To support full Open Source Hardware (OSHWA) compliance while preserving author attribution, copyright over original artwork, and brand identity, repository contents are governed by dedicated licenses:

| Scope | License / Rights | Full Text / Policy |
| :--- | :--- | :--- |
| **Firmware** (`head/firmware/`, `probe/firmware/`) | **GNU GPLv3** + Section 7(b), 7(c), 7(e) | `LICENSE-GPLv3.txt` |
| **Hardware** (`head/hardware/`, `probe/hardware/`) | **CERN-OHL-S v2** (Strongly Reciprocal) | `LICENSE-CERN-OHL-S-v2.txt` |
| **Documentation & Media** (`docs/`, guides, charts, photos) | **CC BY-SA 4.0** *(excludes logos & brand artwork)* | `LICENSE-CC-BY-SA-4.0.txt` |
| **Logos, Artwork & Project Names** (`Bobsonic Lab`, `Bobsonic Photo-Lab`, `Spectrilux V26-0526`, `Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026`, PCB/UI graphics) | **Copyright © All Rights Reserved** *(excluded from open licenses)* | `BRAND_AND_COPYRIGHT.md` |

---

## 1. Firmware License (GNU GPLv3)

The firmware for **Spectrilux V26-0526** (`head/firmware/`) and **Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026** (`probe/firmware/`) is licensed under the **GNU General Public License v3.0 (GPLv3)**.

**You are free to:**
- download, use, modify, and redistribute this code (including commercially).

**Conditions:**
1. **Share-Alike (Copyleft):** any modified or derivative version must remain under GPLv3 with full source code made available.
2. **Attribution (GPLv3 Section 7b & 7c):** original copyright and author notices must be preserved in the source code, splash screen, and device menu (see `head/NOTICE` and `probe/NOTICE`), and any modifications must be clearly marked as distinct from the original release.
3. **Project Names & Copyrighted Logos (GPLv3 Section 7e):** this license grants no rights to use the `Bobsonic Lab`, `Bobsonic Photo-Lab`, `Spectrilux V26-0526`, or `Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026` trade names or copyrighted logos/animations. Official, unmodified builds display the author's logo; commercially distributed forks must remove the logo (`OFFICIAL_BOBSONIC_BUILD 0`) while retaining the required text attribution.

Provided "AS IS", without warranty of any kind.

---

## 2. Hardware, PCB & Gerber License (CERN-OHL-S v2)

Schematics, PCB layouts, BOMs, and fabrication outputs for **Spectrilux V26-0526** (`head/hardware/`) and **Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026** (`probe/hardware/`) are licensed under the **CERN Open Hardware Licence Version 2 — Strongly Reciprocal (CERN-OHL-S v2)**.

**You are free to:**
- manufacture boards for personal use, modify the design, and build derivatives.

**Conditions:**
1. **Strong Reciprocity:** if you distribute or sell this hardware or any modified version, you must publish complete editable design sources under CERN-OHL-S v2 and preserve the original author's source location notice (`head/NOTICE` or `probe/NOTICE`).
2. **Personal Use vs. Commercial Fabrication:** for personal DIY builds, you may fabricate boards as-is with original markings and artwork. For commercial production or resale, you may **NOT** manufacture directly from Gerber files carrying the author's copyrighted logos, decorative artwork, or project brand names — you must edit the source files to remove protected branding before production, keeping only the required text attribution.

Provided "AS IS", without warranty of any kind.

---

## 3. Documentation & Media License (CC BY-SA 4.0)

Documentation, guides, diagrams, measurement charts, and photographs in this repository are licensed under the **Creative Commons Attribution-ShareAlike 4.0 International License (CC BY-SA 4.0)**.

**You are free to:**
- share, copy, adapt, and use these materials for any purpose, including commercially.

**Conditions:**
1. **Attribution (BY):** credit `Szymon Soboń — Bobsonic Lab / Bobsonic Photo-Lab`, link to the original repository and license, and indicate if changes were made.
2. **ShareAlike (SA):** any derivative or remixed materials must be distributed under the same CC BY-SA 4.0 license.
3. **Exclusion of Logos & Brand Artwork:** CC BY-SA 4.0 does **NOT** apply to the `Bobsonic Lab` or `Bobsonic Photo-Lab` logos, UI splash animations, or decorative PCB artwork (stored in `assets/branding/`) — these remain **Copyright © All Rights Reserved** under `BRAND_AND_COPYRIGHT.md`.