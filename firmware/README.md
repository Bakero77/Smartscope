# Smartscope firmware

Firmware voor de Seeed XIAO ESP32S3 in de Smartscope. Ze stuurt de led voor de fiber aan, leest het knopje uit, gaat in slaap en is via Bluetooth Low Energy (BLE) in te stellen.

## Aansluitingen
| XIAO | Naar |
|---|---|
| D0 | knopje (andere poot naar GND) |
| D1 | DIN van het WS2812B-printje |
| D3 | +5V/VDD van het WS2812B-printje (voeding via een pin, zodat de led in slaap echt uit is) |
| GND | GND van het ledprintje en het knopje |
| BAT+ / BAT− (onderkant) | LiPo-batterij |
| A4 (optioneel) | midden van een spanningsdeler 2× 220k tussen BAT+ en GND, om de batterij te meten. Zet dan `BATTERIJ_METEN` op 1. |

## Bediening
- **Kort drukken**: volgende helderheid (2 / 5 / 10 / 20 / 40 / 80 van 255)
- **Dubbel drukken**: volgende kleur (rood, groen, geel, wit)
- **Lang drukken (2 s)**: uit (deep sleep). Druk opnieuw op het knopje om hem aan te zetten.
- **Automatisch uit** na 120 minuten zonder bediening (instelbaar via BLE, 0 = nooit)

De instellingen blijven bewaard als hij uitgaat.

## Instellen met Bluetooth
Open op je gsm **nRF Connect** of **LightBlue**, zoek *Smartscope* en verbind.

| Eigenschap | UUID | Formaat |
|---|---|---|
| Helderheid | `a5e10001-5c0f-4c3e-9b8a-2f6d1f8e0001` | 1 byte, 0–255 |
| Kleur | `a5e10002-5c0f-4c3e-9b8a-2f6d1f8e0001` | 3 bytes R G B, bv. `FF0000` = rood |
| Auto-uit | `a5e10003-5c0f-4c3e-9b8a-2f6d1f8e0001` | 2 bytes, minuten (little-endian), bv. `7800` = 120 |
| Batterij | standaard Battery Service `180F` / `2A19` | % (alleen correct met spanningsdeler) |

## Bouwen en uploaden
1. Open de map `firmware` in VS Code met de PlatformIO-extensie.
2. Sluit de XIAO aan met USB-C.
3. Klik op **Upload** (→). Lukt het uploaden niet: houd de **BOOT**-knop op de XIAO ingedrukt terwijl je de kabel insteekt, en probeer opnieuw.

Bibliotheken: NimBLE-Arduino 2.x en Adafruit NeoPixel. PlatformIO installeert die automatisch.

## Zuinigheid
- De CPU draait op 80 MHz, het zendvermogen staat op 0 dBm en het advertising-interval op 0,5–1 s.
- In deep sleep staan de led én BLE helemaal uit.
- Een WS2812B is officieel voor 3,5–5 V. Op een pin van 3,3 V werkt hij in de praktijk meestal goed. Brandt hij onregelmatig, verbind dan VDD met de 3V3-pin (en dan staat de led in slaap niet helemaal uit).
