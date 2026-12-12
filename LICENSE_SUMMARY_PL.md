# Podsumowanie licencji — Monorepo Spectrilux

**Copyright © 2026 Szymon Soboń — Bobsonic Lab / Bobsonic Photo-Lab**

To repozytorium (monorepo) zawiera dwa urządzenia Open Source Hardware certyfikowane wspólnie jako system **Spectrilux** pod numerem **OSHWA UID [`PL000031`](https://certification.oshwa.org/pl000031.html)**:
- **Głowica (`head/`):** Spectrilux V26-0526 *(OSHWA UID: `PL000031` — certyfikacja systemowa)*
- **Sonda (`probe/`):** Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026 *(OSHWA UID: `PL000031` — certyfikacja systemowa)*

Aby zapewnić pełną zgodność z certyfikacją Open Source Hardware (OSHWA) przy jednoczesnym zabezpieczeniu autorstwa, praw autorskich do grafik oraz tożsamości marki, poszczególne części repozytorium objęte są osobnymi zasadami:

| Zakres | Licencja / status prawny | Pełny tekst / polityka |
| :--- | :--- | :--- |
| **Oprogramowanie** (`head/firmware/`, `probe/firmware/`) | **GNU GPLv3** + Sekcja 7(b), 7(c), 7(e) | `LICENSE-GPLv3.txt` |
| **Sprzęt** (`head/hardware/`, `probe/hardware/`) | **CERN-OHL-S v2** (Silna wzajemność) | `LICENSE-CERN-OHL-S-v2.txt` |
| **Dokumentacja i obrazy** (`docs/`, instrukcje, wykresy, zdjęcia) | **CC BY-SA 4.0** *(bez logo i grafik marki)* | `LICENSE-CC-BY-SA-4.0.txt` |
| **Logo, grafiki i nazwy projektowe** (`Bobsonic Lab`, `Bobsonic Photo-Lab`, `Spectrilux V26-0526`, `Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026`, grafiki PCB/UI) | **Copyright © Wszelkie prawa zastrzeżone (All Rights Reserved)** | `BRAND_AND_COPYRIGHT.md` |

---

## 1. Licencja oprogramowania (GNU GPLv3)

Oprogramowanie dla głowicy **Spectrilux V26-0526** (`head/firmware/`) oraz sondy **Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026** (`probe/firmware/`) jest udostępniane na licencji **GNU General Public License v3.0 (GPLv3)**.

**Wolno Ci:**
- pobierać, używać, modyfikować i rozpowszechniać kod (również komercyjnie).

**Twoje obowiązki:**
1. **Otwartość zmian (Copyleft):** każda zmodyfikowana wersja musi pozostać na GPLv3 wraz z udostępnionym pełnym kodem źródłowym.
2. **Zachowanie autorstwa (Sekcja 7b i 7c GPLv3):** w kodzie, na ekranie startowym oraz w menu urządzenia należy zachować czytelną notę autorską (zobacz `head/NOTICE` i `probe/NOTICE`) oraz wyraźnie oznaczyć wprowadzone zmiany, aby nie wprowadzać w błąd co do pochodzenia wersji.
3. **Ochrona logo i nazw projektu (Sekcja 7e GPLv3):** licencja nie udziela zgody na używanie nazw handlowych `Bobsonic Lab`, `Bobsonic Photo-Lab`, oznaczeń `Spectrilux V26-0526` / `Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026` ani chronionych prawem autorskim logo i animacji. Oficjalny, niezmodyfikowany firmware wyświetla oryginalne logo autora; w zmodyfikowanych wersjach komercyjnych należy je wyłączyć (`OFFICIAL_BOBSONIC_BUILD 0`), zachowując wyłącznie tekstową informację o pierwotnym autorze.

Oprogramowanie dostarczane jest „tak jak jest” (AS IS), bez gwarancji.

---

## 2. Licencja sprzętu, płytek PCB i plików Gerber (CERN-OHL-S v2)

Schematy, projekty PCB, listy BOM oraz pliki produkcyjne **Spectrilux V26-0526** (`head/hardware/`) oraz sondy **Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026** (`probe/hardware/`) są udostępniane na otwartej licencji **CERN Open Hardware Licence Version 2 — Strongly Reciprocal (CERN-OHL-S v2)**.

**Wolno Ci:**
- produkować płytki na użytek własny, modyfikować projekt i tworzyć wersje pochodne.

**Twoje obowiązki:**
1. **Otwartość modyfikacji:** jeśli udostępniasz lub sprzedajesz projekt albo jego modyfikację, musisz udostępnić pełne, edytowalne pliki źródłowe na tej samej licencji CERN-OHL-S v2 oraz wskazać oryginalne repozytorium autora (`head/NOTICE` lub `probe/NOTICE`).
2. **Użytek własny vs sprzedaż gotowych Gerberów:** na użytek prywatny (DIY) możesz wyprodukować płytkę bezpośrednio z oryginalnymi napisami i grafiką. Jeśli produkujesz płytki w celu sprzedaży (komercyjnie), **nie wolno Ci** używać gotowych plików Gerber zawierających autorskie logo, grafiki dekoracyjne i nazwy projektu — przed produkcją musisz usunąć chronione elementy identyfikacji z projektu źródłowego, pozostawiając jedynie tekstową notę licencyjną o pochodzeniu projektu.

Projekt dostarczany jest „tak jak jest” (AS IS), bez gwarancji.

---

## 3. Licencja dokumentacji i materiałów graficznych (CC BY-SA 4.0)

Dokumentacja, instrukcje, opisy, schematy poglądowe, wykresy pomiarowe oraz zdjęcia w tym repozytorium są udostępniane na licencji **Creative Commons Uznanie autorstwa – Na tych samych warunkach 4.0 Międzynarodowe (CC BY-SA 4.0)**.

**Wolno Ci:**
- kopiować, rozpowszechniać, przetwarzać i wykorzystywać materiały (również komercyjnie).

**Twoje obowiązki:**
1. **Uznanie autorstwa (BY):** podaj autora (`Szymon Soboń — Bobsonic Lab / Bobsonic Photo-Lab`), link do oryginalnego repozytorium i licencji oraz wskaż wprowadzone zmiany.
2. **Na tych samych warunkach (SA):** opracowania pochodne muszą być udostępniane na tej samej licencji CC BY-SA 4.0.
3. **Wyłączenie logo i grafik marki:** licencja CC BY-SA 4.0 **NIE obejmuje** autorskich logo `Bobsonic Lab` i `Bobsonic Photo-Lab`, animacji startowych ani grafik dekoracyjnych z PCB i interfejsu (katalog `assets/branding/`) — te utwory podlegają wyłącznemu prawu autorskiemu z pliku `BRAND_AND_COPYRIGHT.md` (All Rights Reserved).