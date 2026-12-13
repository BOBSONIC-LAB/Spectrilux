# Spectrilux — Otwarta głowica LED do skanowania filmów i powiększalnika Multigrade + bezprzewodowa sonda spektrometryczna

[![OSHWA Certified PL000031](https://img.shields.io/badge/OSHWA%20Certified-PL000031-brightgreen)](https://certification.oshwa.org/pl000031.html)

[![Wesprzyj na 4fund.com](https://img.shields.io/badge/4fund.com-Zbi%C3%B3rka%20na%20stanowisko%203D%2FCAD%20(1%20700%20%E2%82%AC)-2ea44f?style=for-the-badge)](https://4fund.com/pl/6euhrt)

**[English version (README.md)](README.md)**

> **Status projektu:** Sprzęt przetestowany i działający (`V26-0526` / `V3-1026`), oficjalnie certyfikowany przez OSHWA jako kompletny system pod numerem UID **[`PL000031`](https://certification.oshwa.org/pl000031.html)**. Firmware w wersji **v2.9-rc1** (testowa finalna — działają pełne sterowanie LED, wysokoczęstotliwościowy PWM, 4-kanałowy skan widma, kalibracja bieli z RGB co `0,1%`, analiza gamutu CIE 1931 oraz łączność bezprzewodowa `ESP-NOW`; mechanika automatycznego transportu filmu 35 mm oraz komora mieszająca v3.0 są w trakcie dalszego rozwoju).

> **Interaktywny symulator menu (na żywo):** [Przetestuj ekran TFT głowicy Spectrilux V26-0526 w przeglądarce](https://bobsonic-lab.github.io/Spectrilux/simulator/) *(wyłącznie podgląd UI na danych symulowanych — może zawierać błędy i nie zastępuje oprogramowania rozwojowego/testowego; zobacz [`docs/simulator/README.md`](docs/simulator/README.md)).*

![Głowica Spectrilux i Sonda Spektrometryczna](docs/images/spectrilux-hero.jpg)
*Więcej zdjęć PCB, ekranów menu TFT i ustawień Arduino IDE: [`docs/images/`](docs/images/)*

---

## Opis systemu

**Spectrilux** to otwarty, dwuurządzeniowy system sprzętowo-programistyczny (Open Source Hardware, OSHWA UID: **[`PL000031`](https://certification.oshwa.org/pl000031.html)**) do digitalizacji filmów analogowych (C-41, E-6, B&W) oraz pracy w ciemni na papierach Multigrade:

1. **Głowica (`head/`) — Spectrilux V26-0526**  
   Źródło światła RGBW o wysokim CRI (matryca `6×9 cm`) sterowane układem `ESP32-S3-WROOM-1U-N16R2`, wyposażone w kolorowy wyświetlacz 2,4" `ST7789` (przełączane menu PL/EN), enkoder obrotowy, 11-bitowy PWM bez migotania (`30–38 kHz`), sprzętowe zabezpieczenie termiczne `TMP302` oraz wbudowane sterowniki `TMC2209` / `DRV8220` i wyjście wyzwalania migawki aparatu.
2. **Sonda (`probe/`) — Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026**  
   Bateryjna, bezprzewodowa sonda spektrometryczna na `ESP32-S3-WROOM-1U-N16R2` z **13-kanałowym czujnikiem optycznym** ams OSRAM `AS7343L-DLGM` (`11 VIS + NIR + Clear`), komunikująca się z głowicą przez `ESP-NOW` do kalibracji punktu bieli w pętli zamkniętej (w tym optycznego znoszenia pomarańczowej maski filmów C-41) oraz pomiarów gamutu CIE 1931.

---

## Jakie problemy rozwiązuje Spectrilux? (Fizyka zamiast zgadywania w programie)

* **Optyczna kompensacja pomarańczowej maski C-41:** Pomarańczowe podłoże negatywu pochłania ok. 1,5–2,5 EV więcej światła niebieskiego niż czerwonego, zależnie od typu filmu. Przy zwykłym białym świetle ekspozycja pod najjaśniejszy kanał czerwony pozostawia kanał niebieski niedoświetlony, blisko poziomu szumu matrycy - kliknięcie pipetą balansu bieli w programie nie odzyskuje fotonów, tylko cyfrowo wzmacnia szum. Równoważenie strumienia RGB optycznie w źródle światła pozwala równomiernie naświetlić wszystkie trzy kanały z maksymalnym stosunkiem sygnału do szumu (SNR).
* **Czystsza separacja barwników (mniejszy przesłuch spektralny):** Wysokie CRI opisuje odbiór światła odbitego przez ludzkie oko, a nie transmisję przez trzy nakładające się warstwy barwników filmu (CMY) na nakładające się filtry matrycy Bayera. Wąskopasmowe kanały RGB trafiają w pasma absorpcji barwników znacznie czyściej, ograniczając przesłuch i zachowując naturalny charakter danej emulsji.
* **Uniwersalność RGBW (35 mm i średni format):** Matryca LED `6×9 cm` (docelowe pole dyfuzora ok. `7,5×11 cm`) obsługuje mały obrazek 35 mm oraz średni format (`6×6`, `6×7`). Wąskopasmowe RGB sprawdza się przy negatywach C-41, ratowaniu wyblakłych slajdów, filmach B&W i eksperymentalnym skanowaniu 3-pass, natomiast 54 białe diody `Bridgelux Thrive 5700K` (wysokie CRI) zapewniają naturalne odwzorowanie slajdów (E-6) jak na podświetlarce oraz wygodne ostrzenie.
* **Zamknięta pętla pomiarowa zamiast ustawiania „na oko”:** Zamiast zgadywać proporcje kanałów na histogramie aparatu, bezprzewodowa 13-kanałowa sonda `AS7343L` mierzy przed zdjęciem światło przechodzące przez podłoże filmu w jego płaszczyźnie, dając optyczną bazę uwzględniającą dryft diod, zmiany PWM i wpływ dyfuzora. Końcowe dostrojenie robi się na RAW z aparatu, ponieważ pasma filtrów `AS7343L` różnią się od filtrów Bayera.
* **Brak bandingu i gotowość do automatyzacji:** 11-bitowy PWM o częstotliwości `30–38 kHz` eliminuje pasy przy krótkich czasach migawki, a wbudowany sterownik silnika `TMC2209` (ze StallGuard) oraz wyjście wyzwalania migawki (`TRIG`) przygotowują płytę pod zautomatyzowany transport filmu.

---

## Główne parametry techniczne

| Parametr | Głowica (`Spectrilux V26-0526`) | Sonda (`Spectrilux Spectroscope V3-1026`) |
| :--- | :--- | :--- |
| **Katalog / OSHWA UID** | [`head/`](head/) — [`PL000031`](https://certification.oshwa.org/pl000031.html) *(system)* | [`probe/`](probe/) — [`PL000031`](https://certification.oshwa.org/pl000031.html) *(system)* |
| **Mikrokontroler** | `ESP32-S3-WROOM-1U-N16R2` (16 MB Flash, 2 MB QSPI PSRAM) | `ESP32-S3-WROOM-1U-N16R2` (16 MB Flash, 2 MB QSPI PSRAM) |
| **Źródło światła / Sensor** | Matryca `6×9 cm` (35 mm, 6×6, 6×7, 6×9): `54× Bridgelux Thrive 5700K` (wysokie CRI) + `48× RGB 3535` | ams OSRAM `AS7343L-DLGM` (13 kanałów optycznych: 11 VIS + NIR + Clear; zgodność pin-to-pin z `TCS34488` po zmianach w kodzie) |
| **Ściemnianie i pomiar** | 11-bit PWM (`30–38 kHz` co 100 Hz), sufity mocy `10–100%` co 1%, kalibracja bieli co `0,1%` | Auto-gain `AGAIN` (`0,5×–64×`), całkowanie `120,1 ms` (3 cykle SMUX), odejmowanie tła |
| **Kalibracja i tryby** | 9 profili bieli z RGB (`D50`, `D55`, `D65`, `D75`, `3200K`, `2856K`, `Ilum. E`, `C-41`, `BALANS RGB`) × 10 progów mocy (`10–100%`), tabela Multigrade B&W | Pętla zamknięta CIE 1931 `x, y` i balans RGB, 4-kanałowy skan widma i liniowości `R/G/B/W` |
| **Interfejs** | TFT 2,4" `ST7789` (`320×240`, menu PL/EN), enkoder + `SW1`/`SW2` | Pierścień `12× GL2121RGB01H-T` (zgodne z WS2812, SMD 2020), sterownik haptyki `DRV8601`, jeden przycisk zasilania i wyzwalania (Opcja A dotyk / Opcja B przycisk) |
| **Zasilanie i ochrona** | 12 V DC (`min. 5 A`), zabezpieczenie termiczne `TMP302`, drivery `UCC27624`, TVS `SMF15A` | USB-C + ładowarka Li-Po (`BQ24073` + zewn. termistor NTC `10 kΩ`), miernik baterii `BQ27621`, LDO `1,8 V` (`LP5912`) + `PCA9306` |
| **Napęd i wyjścia** | `TMC2209` (UART + StallGuard), `DRV8220`, wyzwalanie migawki, `IO1`/`IO8` PWM | Łączność `ESP-NOW` (kanał 1, protokół `0xAA`, pakiet 215 B) |
| **Płytka PCB** | 6-warstwowa, `1,0 mm`, `100 × 100 mm`, 398 elementów na PCB | 6-warstwowa, `0,8 mm`, `39 × 63 mm`, Via-in-Pad (Epoxy Filled & Capped), 94–97 elementów montowanych (100 padów PCB) |

---

## Struktura repozytorium

```text
Spectrilux/
├── LICENSE.md                      # Podsumowanie licencji (EN)
├── LICENSE_SUMMARY_PL.md           # Podsumowanie licencji (PL)
├── LICENSE-CERN-OHL-S-v2.txt       # Pełny tekst licencji sprzętowej
├── LICENSE-GPLv3.txt               # Pełny tekst licencji oprogramowania
├── LICENSE-CC-BY-SA-4.0.txt        # Pełny tekst licencji dokumentacji
├── BRAND_AND_COPYRIGHT.md          # Prawa autorskie do logo, grafik i nazw projektu (All Rights Reserved)
├── NOTICE                          # Główna nota źródłowa i atrybucyjna
├── README.md                       # Dokumentacja główna (EN)
├── README_PL.md                    # Dokumentacja główna (PL)
├── head/                           # Głowica — Spectrilux V26-0526 (OSHWA UID: PL000031)
│   ├── NOTICE
│   ├── hardware/                   # Źródła EasyEDA, schemat PDF, BOM (+ Akcesoria), PCB_FAB_NOTES.md, HARDWARE_LICENSE.md
│   └── firmware/                   # Firmware ESP32-S3 Głowicy (Spectrilux_V26-0526/Spectrilux_V26-0526.ino, GPLv3)
├── probe/                          # Sonda — Spectrilux Spectroscope V3-1026 (OSHWA UID: PL000031)
│   ├── NOTICE
│   ├── hardware/                   # Źródła EasyEDA, schemat PDF, BOM (+ Akcesoria), PCB_FAB_NOTES.md, HARDWARE_LICENSE.md
│   └── firmware/                   # Firmware ESP32-S3 Sondy (Spectrilux_Spectroscope_V3-1026/Spectrilux_Spectroscope_V3-1026.ino, GPLv3)
├── docs/                           # DOCS_FLASHING.md, DOCS_FLASHING_PL.md, DOCS_LICENSE.md, images/, simulator/
└── assets/branding/                # Autorskie logo i grafiki PCB (wyłączone z otwartych licencji)
```

---

## Uruchomienie i kompilacja

### 1. Sprzęt (PCB, produkcja i BOM)
Edytowalne pliki źródłowe z EasyEDA, schematy PDF, zweryfikowane notatki produkcyjne dla JLCPCB oraz kompletne listy elementów BOM (płytka + akcesoria zewnętrzne) znajdują się w katalogach [`head/hardware/`](head/hardware/) oraz [`probe/hardware/`](probe/hardware/):

* **Notatki produkcyjne i montażowe Głowicy:** [`head/hardware/PCB_FAB_NOTES.md`](head/hardware/PCB_FAB_NOTES.md)
* **Notatki produkcyjne i montażowe Sondy (Via-in-Pad i termistor NTC):** [`probe/hardware/PCB_FAB_NOTES.md`](probe/hardware/PCB_FAB_NOTES.md)

*Uwaga dotycząca plików produkcyjnych:* W repozytorium celowo nie publikujemy gotowych paczek Gerber/PnP pod automatyczny montaż PCBA. Każdy konstruktor DIY może wyeksportować pliki produkcyjne bezpośrednio z udostępnionych źródeł CAD — przy zamawianiu elementów należy zawsze korzystać z plików `BOM_*.xlsx` / `.csv` zamiast automatycznego eksportu z CAD. Przy produkcji komercyjnej należy uprzednio usunąć chronione prawem autorskim logo, grafiki dekoracyjne oraz oznaczenia pochodzenia autora i projektu zgodnie z [`BRAND_AND_COPYRIGHT.md`](BRAND_AND_COPYRIGHT.md).

### 2. Kompilacja i wgrywanie oprogramowania (Arduino IDE / PlatformIO)
Oba urządzenia pracują na module `ESP32-S3-WROOM-1U-N16R2` (**Płytka:** `ESP32S3 Dev Module`, **Flash:** `16MB`, **PSRAM:** `QSPI PSRAM`, **Rdzeń:** `arduino-esp32` 2.x, 3.x lub 4.x).

* **Instrukcja wgrywania krok po kroku (PL):** [`docs/DOCS_FLASHING_PL.md`](docs/DOCS_FLASHING_PL.md)
* **Głowica (`head/firmware/Spectrilux_V26-0526/Spectrilux_V26-0526.ino`):**
  * Wymagane biblioteki: `Adafruit GFX Library`, `Adafruit ST7735 and ST7789 Library`, `AnimatedGIF`.
  * Wgrywanie: Zewnętrzny konwerter USB–UART 3,3 V (`TX`, `RX`, `DTR`, `RTS`, `GND`) ze zworką zasilania `SJ1` ustawioną zgodnie z [`docs/DOCS_FLASHING_PL.md`](docs/DOCS_FLASHING_PL.md).
  * Język UI i ekran startowy: Interfejs TFT obsługuje **angielski** (domyślnie) oraz **polski** — przełączany na żywo w **Oknie 4 (`4. MOC I PWM LED` → `JEZYK UI`)** i zapisywany w pamięci NVS. Kod kompiluje się poprawnie również bez pliku logo (wyświetla wówczas tekstowy ekran startowy z notą autorską GPLv3). W komercyjnych forkach należy ustawić `#define OFFICIAL_BOBSONIC_BUILD 0`.
* **Sonda (`probe/firmware/Spectrilux_Spectroscope_V3-1026/Spectrilux_Spectroscope_V3-1026.ino`):**
  * Wymagane biblioteki: `Adafruit NeoPixel`.
  * Wgrywanie: Bezpośrednio przez USB-C (`USB1`) — przycisk `SW1` musi pozostać wciśnięty (lub tymczasowo zwarty) podczas całego wgrywania; szczegóły w [`docs/DOCS_FLASHING_PL.md`](docs/DOCS_FLASHING_PL.md).
  * Parowanie i branding: Automatyczne, dynamiczne parowanie unicast na kanale 1 `ESP-NOW` (bez adresów MAC wpisanych na sztywno). W komercyjnych forkach należy ustawić `#define OFFICIAL_BOBSONIC_BUILD 0`.

---

## Aktualny stan projektu, cele i nadchodzące projekty

### System Spectrilux (`V26-0526` + `V3-1026`)
- [x] **Sprzęt zweryfikowany:** 6-warstwowe PCB Głowicy (`Spectrilux V26-0526`) i bezprzewodowej Sondy (`V3-1026`) zmontowane i przetestowane.
- [x] **Główny firmware (`v2.9-rc1`):** Działają PWM bez migotania (`30–38 kHz`), 4-kanałowy skan widma, kalibracja bieli RGB co `0,1%`, analiza gamutu CIE 1931 oraz łączność `ESP-NOW`.
- [x] **Interaktywny symulator UI:** Podgląd menu na żywo uruchomiony na GitHub Pages.
- [x] **Certyfikacja OSHWA:** Oficjalna certyfikacja dla całego systemu (Głowica + Sonda) pod numerem UID [`PL000031`](https://certification.oshwa.org/pl000031.html).
- [ ] **Obudowy drukowane 3D i komora mieszająca v3.0 (w fazie projektu):** Światłoszczelne obudowy mechaniczne oraz wielostopniowa komora mieszająca bez zwykłej pleksi i rozjaśniaczy optycznych w torze światła — ścianki wyłożone wsuwanymi mechanicznie arkuszami białego PTFE (`0,5–1,0 mm`), cienki dyfuzor objętościowy z czystego PTFE (`ok. 0,5 mm`) oraz niehartowane, odbarwione szkło satynowe **Optiwhite** trawione kwasem (`15–25 mm` szczeliny powietrznej pod ramką negatywu). Docelowa geometria zostanie dobrana doświadczalnie na podstawie pomiarów sondą `AS7343L` oraz zdjęć referencyjnych (*flat-field*).
- [ ] **Automatyczny transport filmu 35 mm:** Mechanika przesuwu filmu na silniku krokowym (`TMC2209` + StallGuard) oraz automatyczne wyzwalanie migawki aparatu.
- [ ] **Stabilne wydanie firmware `v3.0`:** Dopracowanie kalibracji i pełny automatyczny cykl skanowania.

### Otwarte oprogramowanie PC i kierunki eksperymentalne
> *Status: poniższe elementy znajdują się w fazie koncepcji i będą rozwijane równolegle z testami mechaniki i optyki.*

* **Protokół USB-CDC (JSON):** Dwukierunkowy interfejs po natywnym USB `ESP32-S3` do sterowania głowicą i logowania telemetrii klatka po klatce (praca na żywo z PC lub zapis logu sesji offline we Flashu 16 MB).
* **Wsparcie dla otwartego workflow (Darktable / Negadoctor):** Planowany lekki mostek w Pythonie dopisujący zmierzone metadane widmowe oraz generujący wstępne pliki `.xmp`.
* **Eksperymentalny tryb 3-pass RGB (Trichrome):** Testy zautomatyzowanej sekwencji trzech wąskopasmowych ekspozycji R/G/B składanych po stronie PC w 16-bitowy liniowy plik DNG (z osobną korekcją *flat-field* na kanał i subpikselowym wyrównaniem warstw) — temat badawczy zależny od wyników testów optyki i sztywności stanowiska.

### Kolejne projekty rozwijane w Bobsonic Lab
* **Spectrilux Lite** — uproszczona, tańsza wersja głowicy LED zaprojektowana specjalnie pod domową digitalizację negatywów.
* **Półautomatyczny procesor C-41** — urządzenie do precyzyjnego i powtarzalnego wywoływania filmów kolorowych w domu.
* **Zaawansowany, zautomatyzowany wielopunktowy światłomierz** — zmotoryzowane narzędzie do precyzyjnych pomiarów optycznych dla fotografii analogowej.

---

## Pomoc, społeczność i kontakt

* **Zgłaszanie błędów i pytania techniczne:** zakładka **Issues** na GitHubie.
* **Autor, oficjalne zestawy i licencje komercyjne:** Szymon Soboń — **Bobsonic Lab / Bobsonic Photo-Lab** (`bobsonic.lab@gmail.com`).
* **Zbiórka celowa na stanowisko 3D/CAD (`4fund.com` — cel 1 700 €):** Wesprzyj zakup zaplecza do prototypowania (**Bambu Lab X2D Combo z AMS**, Vision Encoder, filamenty techniczne ASA/ABS/PETG z suszarką oraz manipulator **SpaceMouse®**), które pozwoli domknąć obudowy i przystawki wieloformatowe Spectrilux oraz rozwinąć **Spectrilux Lite**, **półautomatyczny procesor C-41** i **zautomatyzowany wielopunktowy światłomierz** → **[Wesprzyj zbiórkę na 4fund.com](https://4fund.com/pl/6euhrt)**
* **Bieżące wydatki projektowe (`buycoffee.to`):** Wsparcie na kolejne rewizje PCB, sensory, komponenty elektroniczne i testy → **[Postaw kawę dla BOBSONIC LAB](https://buycoffee.to/bobsoniclab)**

[![Wesprzyj na 4fund.com](https://img.shields.io/badge/4fund.com-Zbi%C3%B3rka%20na%20stanowisko%203D%2FCAD%20(1%20700%20%E2%82%AC)-2ea44f?style=for-the-badge)](https://4fund.com/pl/6euhrt)

<a href="https://buycoffee.to/bobsoniclab" target="_blank"><img src="https://buycoffee.to/static/img/share/share-button-primary--pl.png" width="292" height="76" alt="Postaw kawę dla BOBSONIC LAB na buycoffee.to"></a>

---

## Licencje i prawa autorskie

**Copyright © 2026 Szymon Soboń — Bobsonic Lab / Bobsonic Photo-Lab**

| Zakres | Licencja / status prawny | Pełny tekst / polityka |
| :--- | :--- | :--- |
| **Oprogramowanie** (`head/firmware/`, `probe/firmware/`) | **GNU GPLv3** + Sekcja 7(b), 7(c), 7(e) | [`LICENSE-GPLv3.txt`](LICENSE-GPLv3.txt) |
| **Sprzęt** (`head/hardware/`, `probe/hardware/`) | **CERN-OHL-S v2** (Silna wzajemność) | [`LICENSE-CERN-OHL-S-v2.txt`](LICENSE-CERN-OHL-S-v2.txt) |
| **Dokumentacja i obrazy** (`docs/`, instrukcje, wykresy, zdjęcia) | **CC BY-SA 4.0** *(bez logo i grafik marki)* | [`LICENSE-CC-BY-SA-4.0.txt`](LICENSE-CC-BY-SA-4.0.txt) |
| **Logo, grafiki i nazwy projektowe** (`Bobsonic Lab`, `Bobsonic Photo-Lab`, `Spectrilux V26-0526`, `Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026`, grafiki PCB/UI) | **Copyright © Wszelkie prawa zastrzeżone (All Rights Reserved)** | [`BRAND_AND_COPYRIGHT.md`](BRAND_AND_COPYRIGHT.md) |

Szczegółowe zasady atrybucji oraz warunki dla wersji komercyjnych opisano w plikach [`LICENSE_SUMMARY_PL.md`](LICENSE_SUMMARY_PL.md), [`head/NOTICE`](head/NOTICE), [`probe/NOTICE`](probe/NOTICE) oraz [`BRAND_AND_COPYRIGHT.md`](BRAND_AND_COPYRIGHT.md).