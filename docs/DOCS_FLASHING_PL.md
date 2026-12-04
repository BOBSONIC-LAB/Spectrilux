# Instrukcja wgrywania oprogramowania (Flashing Guide)

## Wymagania wspólne
* **Arduino IDE** z zainstalowanym pakietem płytek **esp32 by Espressif Systems**
* Wybrana płytka w Arduino IDE: **`ESP32S3 Dev Module`**

---

## 1. Głowica — Spectrilux V26-0526

### Wymagania
* Konwerter **USB–UART (3.3 V)** z wyprowadzonymi liniami: **`TX`**, **`RX`**, **`DTR`**, **`RTS`**, **`GND`**
* Plik projektu: **`Spectrilux_V26-0526.ino`**
* Zasilacz **12 V DC** (jeśli konwerter UART nie zapewnia odpowiedniej wydajności prądowej na linii `3.3 V`)

### Wybór zasilania na czas wgrywania (zworka `SJ1` na spodzie PCB)
Na dolnej stronie PCB znajduje się zworka lutownicza **`SJ1`** wyboru źródła zasilania podczas programowania (**zasilanie z PCB** lub **zasilanie z UART**):

![Przewodnik zworek lutowniczych Głowicy](images/head_jumpers_guide.png)

> [!IMPORTANT]
> Jeśli wybierzesz **zasilanie z UART**, konwerter musi zapewnić wydajność prądową **powyżej 500–800 mA na linii 3.3 V**.
> Jeśli Twój konwerter nie ma tak mocnego stabilizatora 3.3 V (co jest typowe dla większości tanich konwerterów USB–UART), ustaw zworkę **`SJ1`** w pozycji **zasilanie z PCB** i zasil głowicę ze standardowego zasilacza **12 V**.

> [!WARNING]
> Nigdy nie łącz jednocześnie zasilania `3.3 V` z konwertera UART i zasilania z płyty głównej. Zawsze sprawdź położenie zworki **`SJ1`** przed podłączeniem przewodów.

### Procedura krok po kroku
1. Ustaw zworkę wyboru zasilania **`SJ1`** na spodzie PCB zgodnie z możliwościami swojego konwertera UART.
2. Podłącz konwerter USB–UART do złącza UART na głowicy (pamiętaj o skrzyżowaniu linii `TX` ↔ `RX` oraz podłączeniu `DTR`, `RTS` i `GND`) zgodnie ze schematem wyprowadzeń **`head_pinout_guide.png`**:

   ![Rozkład wyprowadzeń złączy Głowicy](images/head_pinout_guide.png)

3. Jeśli wybrałeś zasilanie z PCB, podłącz zasilacz **12 V**. Podłącz konwerter USB–UART do komputera.
4. Otwórz plik **`Spectrilux_V26-0526.ino`** w Arduino IDE.
5. Wybierz właściwy **port COM**, ustaw płytkę na **`ESP32S3 Dev Module`**, a następnie skonfiguruj parametry płytki zgodnie ze zrzutem **`head_ide_board_settings.png`**:

   ![Ustawienia płytki Głowicy w Arduino IDE](images/head_ide_board_settings.png)

6. Kliknij **Wgraj (Upload)**.
   > [!TIP]
   > Dzięki podłączeniu linii **`DTR`** i **`RTS`** głowica wchodzi w tryb bootloadera automatycznie — nie ma potrzeby ręcznego wciskania przycisków na PCB.
7. Po zakończeniu wgrywania odłącz konwerter USB–UART (i przywróć zworkę **`SJ1`** do trybu pracy z PCB, jeśli była przestawiona na UART).

---

## 2. Sonda — Spectrilux Spectroscope V3-1026

### Wymagania
* Kabel **USB 2.0 typu C** (z liniami danych)
* Plik projektu: **`Spectrilux_Spectroscope_V3-1026.ino`**

### Procedura krok po kroku (Opcja B — przycisk chwilowy `SW1`)
1. Podłącz sondę do komputera kablem **USB 2.0 typu C**.
2. Otwórz plik **`Spectrilux_Spectroscope_V3-1026.ino`** w Arduino IDE.
3. Przytrzymaj jednocześnie przyciski **`BOOT`** oraz **`SW1`**.
4. Puść przycisk **`BOOT`**, ale **trzymaj wciśnięty `SW1` przez cały proces wgrywania** (podtrzymuje on zasilanie stabilizatora `3.3 V` w trybie bootloadera).
   > [!TIP]
   > **Wariant wygodniejszy (bez trzymania palcem):** załóż tymczasową zworkę na **`SW1`**, a następnie przytrzymaj przycisk **`BOOT`** podczas podłączania kabla USB-C do komputera (po podłączeniu puść `BOOT`).
5. W Arduino IDE wybierz właściwy **port COM**, ustaw płytkę na **`ESP32S3 Dev Module`**, a następnie skonfiguruj parametry płytki zgodnie ze zrzutem **`probe_ide_board_settings.png`**:

   ![Ustawienia płytki Sondy w Arduino IDE](images/probe_ide_board_settings.png)

6. Kliknij **Wgraj (Upload)**. Po pomyślnym zakończeniu wgrywania odłącz kabel USB-C oraz **usuń tymczasową zworkę z `SW1`** (jeśli była założona).

> [!NOTE]
> **Wariant Opcji A (przycisk dotykowy `U7` / `TTP223` + `TSPAD` zamiast `SW1`):** W domyślnym trybie chwilowym układ `TTP223` przeprowadza auto-rekalibrację po ok. 16 sekundach ciągłego dotyku i wyłącza wyjście, co może odciąć zasilanie `3.3 V` w trakcie wgrywania. Przy montażu Opcji A najbezpieczniej wgrać firmware **przed wlutowaniem `U7`** (podając tymczasowo `+Vinldo` na linię `ESP_SW` przez rezystor `1 kΩ`), albo upewnić się, że wgrywanie zakończy się przed upływem czasu rekalibracji.