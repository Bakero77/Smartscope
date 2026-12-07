# Fiber-scope (richtkijker) – samenvatting stand van zaken
*Laatst bijgewerkt: 5 december 2026*

## Concept
- Een 3D-geprinte scope (koker) voor recurve, met een **verlichte fiber als mikpunt**. Dat mikpunt is de hele bedoeling van de scope en blijft dus altijd.
- Een **WS2812B-ledje** verlicht de fiber in een **oranje doseernaald (23G)**. De naald zit schuin in een gaatje in een plat dek.
- Elektronica: een **Seeed XIAO ESP32S3**, een **tactiel knopje (6×6 mm)** en een **LiPo-batterij**.
- Communicatie via **Bluetooth (BLE)**, niet via wifi, om energie te sparen.

## Oriëntatie (belangrijk)
- **Schutterskant** = de kant waar de **klik-ring** op klikt (de voorkant van het bakje). Daar zitten de **USB-C-opening** en het **knopje**.
- **Doelkant** = de achterkant. Daar zit het **naaldgaatje**, achteraan onder de kap, zodat het pinnetje in het donker zit. De **ledring** zit er recht onder.

## Huidige bestanden (map `OneDrive\Documenten\3D printen\scope`)
| Bestand | Wat |
|---|---|
| `scope_v17_koker.stl` | Koker met klik-ring en 5/16"-24-schroefdraadblok (in één stuk), met 2 mannetjes (zwaluwstaart) aan de onderrand |
| `scope_v20_onderdeel.stl` | Dek en bakje met alle elektronica, met 2 vrouwtjes (gleuven); ligt al klaar om te printen (dek op het bed) |
| `scope_v21_klikdeksel.stl` | Deksel: het oude, goed werkende klikdeksel, alleen langer gemaakt |
| `Scope oud\` | Oude versies (v2–v11, Beiter-bestanden, origineel klikdeksel) |

De oudere bestanden (v13–v19 en `scope_v20_deksel.stl`) mogen weg.

## Opbouw en maten
- **Koker**: binnen Ø39 mm, ongeveer 44 mm lang, wanden ongeveer 2–3 mm.
- **Splitsing**: de koker en het onderdeel schuiven in elkaar via een zwaluwstaart links en rechts, met 0,2 mm speling. Je schuift ze in vanaf de schutterskant, met een aanslag achteraan. Het dek is volledig plat, zonder iets in het zichtveld.
- **Naaldgaatje**: Ø0,9 mm, 30° schuin met de tip naar de schutter. Het kokertje dat de naald recht houdt, zit onder het dek, binnen de ledring.
- **Ledring**: binnen ongeveer Ø9,8–10,3 mm voor een ledprintje van Ø9,5 mm (2,5 mm hoog). Een lipje klemt het printje met ongeveer 0,3 mm.
- **XIAO**: tussen geleiders, vooraan tegen de voorwand (USB-C door de opening), 3,5 mm uit het midden naar rechts. Achteraan zitten 2 aanslagplaatjes.
- **Knopje**: in de voorwand, links naast de USB. Het vakje is 7,4 mm breed (de pootjes zitten opzij) en open aan de kant van het deksel. Erachter zit een steunpaaltje van 1 mm. Steeltje door een gat van Ø4,2 mm in een wand van 1 mm.
- **Deksel**: klikt in 2 gleuven, in de voor- en achterwand (ongeveer 0,8 mm diep, 2 mm hoog, 9 mm breed).

## Geleerde lessen
- Lipjes en klikpootjes hebben een **afschuining** nodig om in te glijden, en mogen niet te ver uitsteken (ongeveer 0,5 mm). Anders breken ze af.
- **Bruggen** hebben minstens **3 lagen** materiaal erboven nodig om glad te zijn. Dat is ongeveer 0,6 mm bij lagen van 0,2 mm.
- Een **beproefd ontwerp** (zoals het oude klikdeksel) beter aanpassen dan opnieuw tekenen.
- Wijzigingen in ElegooSlicer veranderen een lopende print niet. Live bijsturen kan alleen voor temperatuur, snelheid, flow, ventilator en Z-offset.

## Openstaande punten
1. **Kleinere batterij**, maximaal 20 mm lang: voorkeur **402020** (4×20×20 mm, ongeveer 100–120 mAh). Niet kleiner dan ongeveer 100 mAh, want de XIAO laadt aan ongeveer 100 mA.
2. **Scope korter maken**: idee om de **led los te koppelen van de pin**. Een buigzame fiber (PMMA/POF 0,5 mm, buigstraal ongeveer 5 mm; glas alleen met een ruime bocht van 10–15 mm) brengt het licht van de led naast de XIAO naar de naald. Het bakje wordt dan ongeveer 30 mm in plaats van 40. Nog na te vragen: welke fiber zit er nu in de naald?
3. **Versie voor target archery met lens**:
   - De lens komt aan de **doelkant**.
   - De lens ligt op een schouder in de koker, met een **dichting** erop, en wordt vastgezet met een **draaiende schroefring** (spoed ongeveer 1,5 mm).
   - Nog nodig: diameter en dikte van de lens, sterkte, maten van de dichting, en bevestiging (waarschijnlijk dezelfde 5/16"-24).
4. **Beter systeem om te solderen**: nog te bepalen wat precies (een houder voor de onderdelen, of het wegwerken van de draden).

## Tips voor de software (BLE en zuinig)
- Gebruik de bibliotheek NimBLE-Arduino, met een advertising-interval van 500–1000 ms.
- Zet de CPU op 80 MHz en gebruik light sleep tussendoor.
- Laat het knopje de XIAO uit deep sleep wekken.
- Zet de led op 5–10% helderheid. Een WS2812 trekt ongeveer 1 mA, zelfs als hij uit staat.

## Inhoud van deze repository
- `stl/` – printklare bestanden: koker, onderdeel (met dek en elektronica) en klikdeksel
- `bron/` – het volledige model in één stuk (v16), vóór het in koker en onderdeel gesplitst werd
- `scripts/splits_koker_onderdeel.py` – splitst het volledige model in koker en onderdeel, met de zwaluwstaarten (Python, trimesh en manifold3d). De latere aanpassingen aan het onderdeel (v18–v20: knopvakje, ledring, aanslag XIAO, lipje) zijn direct op de STL gedaan en zitten nog niet in dit script.
- `firmware/` – firmware voor de XIAO nRF52840 Sense (`smartscope_nrf52/`), plus een oude ESP32S3-versie; `index.html` is de gsm-bediening (Web Bluetooth)
- `print/` – complete printplaat (OrcaSlicer/ElegooSlicer 3mf) met alle onderdelen en printinstellingen
