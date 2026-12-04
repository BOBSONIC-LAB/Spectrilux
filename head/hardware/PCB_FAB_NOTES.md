# PCB Fabrication & Flashing Notes — Spectrilux V26-0526 (Head)

**Language:** [English](#english) | [Polski](#polski)

---

## English

> [!IMPORTANT]
> **Mandatory Fabrication Remark (Via-in-Pad):**  
> When placing a PCB order, select **Epoxy Filled & Capped** AND attach the following remark in the manufacturer's order notes (*PCB Remark*):  
> `NOTE: ALL VIAS ON THIS BOARD MUST BE EPOXY FILLED AND CAPPED.`

### PCB Specification (Verified at JLCPCB)

| Parameter | Specification |
| :--- | :--- |
| **Dimensions** | `100 mm × 100 mm` |
| **Layers** | `6` |
| **Material** | `FR-4, TG170` |
| **Board Thickness** | `1.0 mm` |
| **Stackup** | Standard JLCPCB 6-layer stackup (no custom stackup required) |
| **Copper Weight** | `1 oz` outer / `1 oz` inner *(recommended for LED matrix current & thermal spreading)* |
| **Via Covering** | **Epoxy Filled & Capped — ALL vias** *(add fab remark above)* |
| **Min. Via Size** | `0.3 mm` hole / `0.4–0.45 mm` diameter |
| **Surface Finish** | `ENIG` (Gold Thickness: `1U"`) — flat pads recommended for `QFN-28` (`TMC2209`), `DFN`, and `0402` |
| **Impedance Control** | Not required |
| **Electrical Test / Quality** | Flying Probe Fully Test, `IPC Class 2`, outline tolerance `±0.2 mm` |
| **Soldermask / Silkscreen** | Green / White *(or user preference; Ink-jet Silkscreen)* |

### BOM & Assembly Notes
* **Authoritative BOM:** Always source components using **`BOM_Spectrilux_V26-0526.xlsx` / `.csv`** and **`BOM_Accessories_Spectrilux_V26-0526.xlsx` / `.csv`** rather than auto-exported EasyEDA BOM/LCSC fields.
* **Power Resistors (`1206`):** `R51`/`R52` (`0.11 Ω` for `TMC2209`) require **1 W (1%)** rating; LED matrix current-limiting resistors (`18 Ω`, `20 Ω`, `22 Ω`, `39 Ω`) require **min. 0.5 W** (0.75–1 W preferred).
* **Thermal Interface:** Mount the `60 × 100 mm` aluminum heatsink using a **≥ 2 mm** high-conductivity thermal pad as marked on the bottom silkscreen.

### Solder Jumpers & Connectors Pinout

![Head Solder Jumpers Guide](../../docs/images/head_jumpers_guide.png)

![Head Connectors Pinout Guide](../../docs/images/head_pinout_guide.png)

### Firmware Flashing
* **Primary:** 6-pin `UART` header (`U0TX`, `U0RX`, `DTR`, `RTS`, `GND`, `3.3V IN`) using an external 3.3 V USB–UART converter, with power selection jumper **`SJ1`** set appropriately.
* **Optional:** Native `USB 2.0 Full-Speed` via the `I2C` header (`GPIO19`/`GPIO20` are shared and can be reconfigured in firmware).
* For the complete step-by-step procedure, jumper safety warnings, and Arduino IDE board settings, see **[`docs/DOCS_FLASHING.md`](../../docs/DOCS_FLASHING.md)**.

---

## Polski

> [!IMPORTANT]
> **Obowiązkowa uwaga do zamówienia PCB (Via-in-Pad):**  
> Składając zamówienie na produkcję płytek, wybierz opcję **Epoxy Filled & Capped** ORAZ dopisz w polu uwag dla fabryki (*PCB Remark*) poniższą notkę:  
> `NOTE: ALL VIAS ON THIS BOARD MUST BE EPOXY FILLED AND CAPPED.`

### Specyfikacja PCB (zweryfikowana w JLCPCB)

| Parametr | Wartość |
| :--- | :--- |
| **Wymiary** | `100 mm × 100 mm` |
| **Liczba warstw** | `6` |
| **Materiał** | `FR-4, TG170` |
| **Grubość laminatu** | `1,0 mm` |
| **Stackup** | Standardowy stackup 6-warstwowy JLCPCB (bez wymogu konkretnego stackupu) |
| **Grubość miedzi** | `1 oz` zewnętrzne / `1 oz` wewnętrzne *(zalecane ze względu na prądy matrycy LED i odprowadzanie ciepła)* |
| **Pokrycie przelotek** | **Epoxy Filled & Capped — WSZYSTKIE przelotki** *(załącz notkę powyżej)* |
| **Min. przelotka** | otwór `0,3 mm` / średnica `0,4–0,45 mm` |
| **Pokrycie padów** | `ENIG` (grubość złota: `1U"`) — płaskie pady zalecane pod `QFN-28` (`TMC2209`), `DFN` i `0402` |
| **Kontrola impedancji** | Nie wymagana |
| **Test / jakość** | Flying Probe Fully Test, `IPC Class 2`, tolerancja obrysu `±0,2 mm` |
| **Soldermaska / opis** | Zielona / Biała *(lub wg preferencji; Ink-jet Silkscreen)* |

### Uwagi do BOM i montażu
* **Obowiązująca lista BOM:** Przy zamawianiu elementów zawsze korzystaj z plików **`BOM_Spectrilux_V26-0526.xlsx` / `.csv`** oraz **`BOM_Accessories_Spectrilux_V26-0526.xlsx` / `.csv`**, a nie z automatycznego eksportu BOM/LCSC z EasyEDA.
* **Rezystory mocy (`1206`):** `R51`/`R52` (`0,11 Ω` dla `TMC2209`) wymagają mocy **1 W (1%)**, a rezystory matrycy LED (`18 Ω`, `20 Ω`, `22 Ω`, `39 Ω`) — **min. 0,5 W** (zalecane 0,75–1 W).
* **Interfejs termiczny:** Radiator aluminiowy `60 × 100 mm` należy zamontować przez termopad o grubości **≥ 2 mm** (zgodnie z nadrukiem na spodzie PCB).

### Zworki lutownicze i rozkład wyprowadzeń (Pinout)

![Przewodnik zworek lutowniczych Głowicy](../../docs/images/head_jumpers_guide.png)

![Rozkład wyprowadzeń złączy Głowicy](../../docs/images/head_pinout_guide.png)

### Wgrywanie firmware
* **Domyślnie:** 6-pinowe złącze `UART` (`U0TX`, `U0RX`, `DTR`, `RTS`, `GND`, `3.3V IN`) przez zewnętrzny konwerter USB–UART 3,3 V z odpowiednio ustawioną zworką wyboru zasilania **`SJ1`**.
* **Opcjonalnie:** Natywne `USB 2.0 Full-Speed` przez złącze `I2C` (piny `GPIO19`/`GPIO20` są współdzielone — do zmiany w kodzie).
* Pełną procedurę krok po kroku, ostrzeżenia dotyczące zworki **`SJ1`** oraz ustawienia Arduino IDE znajdziesz w **[`docs/DOCS_FLASHING_PL.md`](../../docs/DOCS_FLASHING_PL.md)**.