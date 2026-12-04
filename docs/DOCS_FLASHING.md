# Firmware Flashing Guide

## Common Requirements
* **Arduino IDE** with the **esp32 by Espressif Systems** board package installed
* Selected board in Arduino IDE: **`ESP32S3 Dev Module`**

---

## 1. Head — Spectrilux V26-0526

### Requirements
* **USB–UART converter (3.3 V)** with broken-out pins: **`TX`**, **`RX`**, **`DTR`**, **`RTS`**, **`GND`**
* Project file: **`Spectrilux_V26-0526.ino`**
* **12 V DC** power supply (required if the UART converter cannot deliver sufficient current on the `3.3 V` rail)

### Power Source Selection During Flashing (Bottom PCB Jumper `SJ1`)
On the bottom side of the PCB, solder jumper **`SJ1`** selects the power source during programming (**PCB power** or **UART power**):

![Head Solder Jumpers Guide](images/head_jumpers_guide.png)

> [!IMPORTANT]
> If you select **UART power**, the converter must be able to supply **more than 500–800 mA on the 3.3 V rail**.
> If your converter does not have a sufficiently strong 3.3 V regulator (which is common for most budget USB–UART adapters), set jumper **`SJ1`** to **PCB power** and power the head from a standard **12 V** power supply.

> [!WARNING]
> Never apply `3.3 V` power from the UART converter and main board power at the same time. Always verify the **`SJ1`** jumper position before connecting any cables.

### Step-by-Step Procedure
1. Set power selection jumper **`SJ1`** on the bottom of the PCB according to your UART converter's capabilities.
2. Connect the USB–UART converter to the UART header on the head (remember to cross `TX` ↔ `RX` and connect `DTR`, `RTS`, and `GND`) following **`head_pinout_guide.png`**:

   ![Head Connectors Pinout Guide](images/head_pinout_guide.png)

3. If using PCB power, connect the **12 V** power supply. Connect the USB–UART converter to your computer.
4. Open **`Spectrilux_V26-0526.ino`** in Arduino IDE.
5. Select the correct **COM port**, set the board to **`ESP32S3 Dev Module`**, and configure the board settings exactly as shown in **`head_ide_board_settings.png`**:

   ![Head Arduino IDE Board Settings](images/head_ide_board_settings.png)

6. Click **Upload**.
   > [!TIP]
   > With **`DTR`** and **`RTS`** connected, the head enters bootloader mode automatically — no manual button presses on the PCB are required.
7. Once flashing is complete, disconnect the USB–UART converter (and return jumper **`SJ1`** to PCB power if it was set to UART).

---

## 2. Probe — Spectrilux Spectroscope V3-1026

### Requirements
* **USB 2.0 Type-C** cable (with data lines)
* Project file: **`Spectrilux_Spectroscope_V3-1026.ino`**

### Step-by-Step Procedure (Option B — Tactile Switch `SW1`)
1. Connect the probe to your computer using a **USB 2.0 Type-C** cable.
2. Open **`Spectrilux_Spectroscope_V3-1026.ino`** in Arduino IDE.
3. Press and hold both the **`BOOT`** and **`SW1`** buttons simultaneously.
4. Release the **`BOOT`** button, but **keep holding `SW1` throughout the entire flashing process** (it keeps the `3.3 V` LDO enabled while the MCU is in bootloader mode).
   > [!TIP]
   > **Easier method (hands-free):** place a temporary jumper across **`SW1`**, then hold the **`BOOT`** button while plugging the USB-C cable into your computer (release `BOOT` once connected).
5. In Arduino IDE, select the correct **COM port**, set the board to **`ESP32S3 Dev Module`**, and configure the board settings exactly as shown in **`probe_ide_board_settings.png`**:

   ![Probe Arduino IDE Board Settings](images/probe_ide_board_settings.png)

6. Click **Upload**. Once flashing completes successfully, disconnect the USB-C cable and **remove the temporary jumper from `SW1`** (if used).

> [!NOTE]
> **Option A builds (Capacitive Touch `U7` / `TTP223` + `TSPAD` instead of `SW1`):** In default momentary mode, the `TTP223` auto-recalibrates and drops its output after ~16 seconds of continuous touch, which can power down the `3.3 V` LDO mid-upload. If you assemble Option A, flash the firmware **before soldering `U7`** (temporarily pulling `ESP_SW` to `+Vinldo` via a `1 kΩ` resistor), or ensure the upload finishes within the touch timeout.