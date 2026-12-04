# PCB Fabrication & Flashing Notes — Spectrilux Spectroscope V3-1026 (Probe)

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
| **Dimensions** | `39 mm × 63 mm` |
| **Layers** | `6` |
| **Material** | `FR-4, TG170` |
| **Board Thickness** | `0.8 mm` |
| **Stackup** | JLCPCB standard 6-layer stackup: **`JLC06081H-2116`** |
| **Copper Weight** | `1 oz` outer / `0.5 oz` inner |
| **Via Covering** | **Epoxy Filled & Capped — ALL vias** *(add fab remark above)* |
| **Min. Via Size** | `0.3 mm` hole / `0.4–0.45 mm` diameter |
| **Surface Finish** | `OSP` *(verified in production)* or `ENIG` *(recommended for longer shelf life; flat finish required for `DSBGA-9` `BQ27621` & `OLGA-8` `AS7343L-DLGM`)* |
| **Impedance Control** | Not required — `USB 2.0 Full-Speed` (`12 Mbps`) traces are already geometry-matched to `JLC06081H-2116` |
| **Electrical Test / Quality** | Flying Probe Fully Test, `IPC Class 2`, outline tolerance `±0.2 mm` |
| **Soldermask / Silkscreen** | Green / White *(or user preference; Ink-jet Silkscreen)* |

### BOM & Assembly Notes
* **Authoritative BOM:** Always source components using **`BOM_Spectrilux_Spectroscope_V3-1026.xlsx` / `.csv`** and **`BOM_Accessories_Spectrilux_Spectroscope_V3-1026.xlsx` / `.csv`** rather than auto-exported EasyEDA BOM/LCSC fields.
* **Mandatory `10 kΩ` NTC Thermistor (`BQ24073` `TS` pin):** Solder a `10 kΩ` NTC thermistor across the **`NTC`** and **`NTCG`** pads and attach it to the Li-Po cell. Charging will not start if the `TS` pin is left open.
* **Button Assembly Options (Mutually Exclusive):** Populate either **Option A (Capacitive Touch:** `U7`, `C28`, `C29`, `TSPAD`) **OR** **Option B (Tactile Switch:** `SW1`, `R25`, `C30`) — never both. See the `Summary_Podsumowanie` tab in the BOM spreadsheet for DNP rules.
* **Optical Sensor (`U4`):** Default firmware targets **`AS7343L-DLGM`** (`ID 0x81`). **`TCS34488`** is a newer pin-to-pin compatible replacement, but requires firmware adaptation.

### Firmware Flashing
* **Directly via onboard `USB-C` (`USB1`).**
* During upload, **`SW1` must remain held (or temporarily bridged)** to keep the `3.3 V` LDO enabled while entering bootloader mode. For the complete step-by-step procedure (including Option A touch builds) and Arduino IDE board settings, see **[`docs/DOCS_FLASHING.md`](../../docs/DOCS_FLASHING.md)**.

---

## Polski

> [!IMPORTANT]
> **Obowiązkowa uwaga do zamówienia PCB (Via-in-Pad):**  
> Składając zamówienie na produkcję płytek, wybierz opcję **Epoxy Filled & Capped** ORAZ dopisz w polu uwag dla fabryki (*PCB Remark*) poniższą notkę:  
> `NOTE: ALL VIAS ON THIS BOARD MUST BE EPOXY FILLED AND CAPPED.`

### Specyfikacja PCB (zweryfikowana w JLCPCB)

| Parametr | Wartość |
| :--- | :--- |
| **Wymiary** | `39 mm × 63 mm` |
| **Liczba warstw** | `6` |
| **Materiał** | `FR-4, TG170` |
| **Grubość laminatu** | `0,8 mm` |
| **Stackup** | Standardowy stackup 6-warstwowy JLCPCB: **`JLC06081H-2116`** |
| **Grubość miedzi** | `1 oz` zewnętrzne / `0,5 oz` wewnętrzne |
| **Pokrycie przelotek** | **Epoxy Filled & Capped — WSZYSTKIE przelotki** *(załącz notkę powyżej)* |
| **Min. przelotka** | otwór `0,3 mm` / średnica `0,4–0,45 mm` |
| **Pokrycie padów** | `OSP` *(zweryfikowane w produkcji)* lub `ENIG` *(zalecane przy dłuższym przechowywaniu; płaskie pady są wymagane pod `DSBGA-9` `BQ27621` i `OLGA-8` `AS7343L-DLGM`)* |
| **Kontrola impedancji** | Nie wymagana — geometria ścieżek `USB 2.0 Full-Speed` (`12 Mb/s`) jest już wyliczona pod stackup `JLC06081H-2116` |
| **Test / jakość** | Flying Probe Fully Test, `IPC Class 2`, tolerancja obrysu `±0,2 mm` |
| **Soldermaska / opis** | Zielona / Biała *(lub wg preferencji; Ink-jet Silkscreen)* |

### Uwagi do BOM i montażu
* **Obowiązująca lista BOM:** Przy zamawianiu elementów zawsze korzystaj z plików **`BOM_Spectrilux_Spectroscope_V3-1026.xlsx` / `.csv`** oraz **`BOM_Accessories_Spectrilux_Spectroscope_V3-1026.xlsx` / `.csv`**, a nie z automatycznego eksportu BOM/LCSC z EasyEDA.
* **Obowiązkowy termistor NTC `10 kΩ` (pin `TS` ładowarki `BQ24073`):** Przylutuj termistor NTC `10 kΩ` między pady **`NTC`** i **`NTCG`** i zamocuj go przy ogniwie Li-Po. Z otwartym pinem `TS` ładowanie nie wystartuje.
* **Warianty przycisku (wykluczają się wzajemnie):** Montuj wyłącznie **Opcję A (dotyk:** `U7`, `C28`, `C29`, `TSPAD`) **ALBO** **Opcję B (przycisk chwilowy:** `SW1`, `R25`, `C30`) — nigdy obu naraz. Zasady DNP opisano w zakładce `Summary_Podsumowanie` w pliku BOM.
* **Czujnik optyczny (`U4`):** Domyślny firmware obsługuje **`AS7343L-DLGM`** (`ID 0x81`). **`TCS34488`** jest nowszym zamiennikiem pin-to-pin, ale wymaga zmian w kodzie.

### Wgrywanie firmware
* **Bezpośrednio przez wbudowane złącze `USB-C` (`USB1`).**
* Podczas wgrywania przycisk **`SW1` musi pozostać wciśnięty (lub tymczasowo zwarty)**, aby podtrzymać zasilanie stabilizatora `3,3 V` w trybie bootloadera. Pełną procedurę krok po kroku (w tym dla Opcji A z dotykiem) oraz ustawienia Arduino IDE znajdziesz w **[`docs/DOCS_FLASHING_PL.md`](../../docs/DOCS_FLASHING_PL.md)**.