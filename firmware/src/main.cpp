// ============================================================================
//  Smartscope – verlichte fiber voor boogvizier
//  Seeed XIAO ESP32S3 + 1x WS2812B (SMD-printje of 5 mm-doorsteekled) + 1 drukknop + LiPo
//
//  Bediening knop:
//    kort drukken      -> volgende helderheid
//    dubbel drukken    -> volgende kleur
//    lang drukken (2s) -> uit (deep sleep); knop opnieuw indrukken = aan
//
//  Bluetooth (BLE, naam "Smartscope"): instellen met nRF Connect of LightBlue
//    helderheid  (1 byte, 0-255)
//    kleur       (3 bytes, R G B)
//    auto-uit    (2 bytes, minuten, 0 = nooit)
//    batterij    (standaard Battery Service, alleen met spanningsdeler)
//
//  Instellingen blijven bewaard na uitschakelen (NVS / Preferences).
// ============================================================================

#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>

// ---------------------------------------------------------------- aansluitingen
// Knop: tussen D0 en GND (interne pull-up). D0 = GPIO1, kan de XIAO uit deep sleep wekken.
#define PIN_KNOP        D0
#define GPIO_KNOP       GPIO_NUM_1
// Led data-ingang (DIN) op D1
#define PIN_LED_DATA    D1
// Led voeding (+5V/VDD van het ledprintje) op D3 in plaats van 3V3:
// zo staat de led echt stroomloos in slaap (een WS2812 trekt ~1 mA zelfs als hij "uit" is).
// Bij lage helderheid (<= ~15 mA) kan een GPIO dat makkelijk leveren.
#define PIN_LED_VOEDING D3

// Kleurvolgorde van de led. SMD-WS2812B = NEO_GRB.
// Bij 5 mm-WS2812B/PL9823 (doorsteek) is dat vaak NEO_RGB: geeft "rood" groen, wissel dan.
#define LED_KLEURVOLGORDE NEO_GRB

// Optioneel: batterijspanning via spanningsdeler 2x 220k (BAT+ -> 220k -> A4 -> 220k -> GND)
// Zet op 0 als je geen spanningsdeler hebt gemonteerd.
#define BATTERIJ_METEN  0
#define PIN_BATTERIJ    A4

// ---------------------------------------------------------------- instellingen
static const uint8_t HELDERHEDEN[] = {2, 5, 10, 20, 40, 80};    // fiber heeft weinig nodig
static const uint8_t KLEUREN[][3] = {
  {255,   0,   0},   // rood
  {  0, 255,   0},   // groen
  {255, 160,   0},   // geel/oranje
  {255, 255, 255},   // wit
};
static const uint8_t AANTAL_HELDER = sizeof(HELDERHEDEN);
static const uint8_t AANTAL_KLEUR  = sizeof(KLEUREN) / 3;

static const uint32_t LANG_DRUKKEN_MS   = 2000;
static const uint32_t DUBBEL_VENSTER_MS = 350;
static const uint32_t DEBOUNCE_MS       = 30;

// BLE UUID's (eigen service)
#define UUID_SERVICE    "a5e10000-5c0f-4c3e-9b8a-2f6d1f8e0001"
#define UUID_HELDERHEID "a5e10001-5c0f-4c3e-9b8a-2f6d1f8e0001"
#define UUID_KLEUR      "a5e10002-5c0f-4c3e-9b8a-2f6d1f8e0001"
#define UUID_AUTO_UIT   "a5e10003-5c0f-4c3e-9b8a-2f6d1f8e0001"

// ---------------------------------------------------------------- toestand
Adafruit_NeoPixel led(1, PIN_LED_DATA, LED_KLEURVOLGORDE + NEO_KHZ800);
Preferences prefs;

uint8_t  helderheid = 10;
uint8_t  kleur[3]   = {255, 0, 0};
uint16_t autoUitMin = 120;            // na 2 uur zonder bediening uit
uint32_t laatsteActiviteit = 0;
bool     opslaanNodig = false;
uint32_t opslaanNa = 0;

NimBLECharacteristic* chHelder  = nullptr;
NimBLECharacteristic* chKleur   = nullptr;
NimBLECharacteristic* chAutoUit = nullptr;
NimBLECharacteristic* chBatt    = nullptr;

// ---------------------------------------------------------------- led
void ledToon() {
  led.setBrightness(helderheid);
  led.setPixelColor(0, led.Color(kleur[0], kleur[1], kleur[2]));
  led.show();
}

void ledUit() {
  led.clear();
  led.show();
  digitalWrite(PIN_LED_VOEDING, LOW);
}

// ---------------------------------------------------------------- opslaan (vertraagd, spaart flash)
void markeerGewijzigd() {
  opslaanNodig = true;
  opslaanNa = millis() + 3000;
  laatsteActiviteit = millis();
}

void opslaan() {
  prefs.putUChar("helder", helderheid);
  prefs.putBytes("kleur", kleur, 3);
  prefs.putUShort("autouit", autoUitMin);
  opslaanNodig = false;
}

void laden() {
  helderheid = prefs.getUChar("helder", helderheid);
  prefs.getBytes("kleur", kleur, 3);
  autoUitMin = prefs.getUShort("autouit", autoUitMin);
}

void bleBijwerken() {
  if (chHelder)  chHelder->setValue(&helderheid, 1);
  if (chKleur)   chKleur->setValue(kleur, 3);
  if (chAutoUit) chAutoUit->setValue((uint8_t*)&autoUitMin, 2);
}

// ---------------------------------------------------------------- batterij
uint8_t batterijProcent() {
#if BATTERIJ_METEN
  uint32_t mv = analogReadMilliVolts(PIN_BATTERIJ) * 2;   // deler 1:2
  if (mv >= 4150) return 100;
  if (mv <= 3300) return 0;
  return (uint8_t)((mv - 3300) * 100 / (4150 - 3300));
#else
  return 100;
#endif
}

// ---------------------------------------------------------------- slaap
void gaSlapen() {
  if (opslaanNodig) opslaan();
  ledUit();
  NimBLEDevice::deinit(true);

  // wachten tot de knop los is, anders word je meteen terug wakker
  while (digitalRead(PIN_KNOP) == LOW) delay(10);
  delay(50);

  rtc_gpio_pullup_en(GPIO_KNOP);
  rtc_gpio_pulldown_dis(GPIO_KNOP);
  esp_sleep_enable_ext0_wakeup(GPIO_KNOP, 0);   // wakker bij LOW (knop ingedrukt)
  esp_deep_sleep_start();
}

// ---------------------------------------------------------------- knop
enum class Knop { Geen, Kort, Dubbel, Lang };

Knop leesKnop() {
  static bool     vorige = HIGH;
  static uint32_t neerTijd = 0, losTijd = 0, wisselTijd = 0;
  static uint8_t  klikken = 0;
  static bool     langGemeld = false;

  bool nu = digitalRead(PIN_KNOP);
  uint32_t t = millis();

  if (nu != vorige && t - wisselTijd > DEBOUNCE_MS) {
    wisselTijd = t;
    vorige = nu;
    if (nu == LOW) {                 // ingedrukt
      neerTijd = t;
      langGemeld = false;
    } else {                         // losgelaten
      if (!langGemeld) { klikken++; losTijd = t; }
    }
  }

  if (vorige == LOW && !langGemeld && t - neerTijd >= LANG_DRUKKEN_MS) {
    langGemeld = true;
    klikken = 0;
    return Knop::Lang;
  }

  if (klikken > 0 && vorige == HIGH && t - losTijd > DUBBEL_VENSTER_MS) {
    Knop k = (klikken >= 2) ? Knop::Dubbel : Knop::Kort;
    klikken = 0;
    return k;
  }
  return Knop::Geen;
}

uint8_t indexHelderheid() {
  for (uint8_t i = 0; i < AANTAL_HELDER; i++)
    if (HELDERHEDEN[i] >= helderheid) return i;
  return AANTAL_HELDER - 1;
}

uint8_t indexKleur() {
  for (uint8_t i = 0; i < AANTAL_KLEUR; i++)
    if (memcmp(KLEUREN[i], kleur, 3) == 0) return i;
  return AANTAL_KLEUR - 1;
}

// ---------------------------------------------------------------- BLE callbacks
class SchrijfCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
    NimBLEAttValue v = c->getValue();
    if (c == chHelder && v.size() >= 1) {
      helderheid = v[0];
    } else if (c == chKleur && v.size() >= 3) {
      memcpy(kleur, v.data(), 3);
    } else if (c == chAutoUit && v.size() >= 2) {
      autoUitMin = v[0] | (v[1] << 8);
    } else {
      return;
    }
    ledToon();
    markeerGewijzigd();
  }
};

class ServerCallbacks : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s, NimBLEConnInfo& info) override {
    laatsteActiviteit = millis();
    // ruim verbindingsinterval = zuinig (in eenheden van 1,25 ms: 80-160 ms)
    s->updateConnParams(info.getConnHandle(), 64, 128, 0, 400);
  }
  void onDisconnect(NimBLEServer* s, NimBLEConnInfo& info, int reason) override {
    NimBLEDevice::startAdvertising();
  }
};

static SchrijfCallbacks schrijfCb;
static ServerCallbacks  serverCb;

void bleStart() {
  NimBLEDevice::init("Smartscope");
  NimBLEDevice::setPower(0);                       // 0 dBm: genoeg voor een paar meter
  NimBLEServer* server = NimBLEDevice::createServer();
  server->setCallbacks(&serverCb);

  NimBLEService* svc = server->createService(UUID_SERVICE);
  const uint32_t rw = NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE;
  chHelder  = svc->createCharacteristic(UUID_HELDERHEID, rw);
  chKleur   = svc->createCharacteristic(UUID_KLEUR, rw);
  chAutoUit = svc->createCharacteristic(UUID_AUTO_UIT, rw);
  chHelder->setCallbacks(&schrijfCb);
  chKleur->setCallbacks(&schrijfCb);
  chAutoUit->setCallbacks(&schrijfCb);
  svc->start();

  NimBLEService* batt = server->createService(NimBLEUUID((uint16_t)0x180F));
  chBatt = batt->createCharacteristic(NimBLEUUID((uint16_t)0x2A19),
                                      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  uint8_t p = batterijProcent();
  chBatt->setValue(&p, 1);
  batt->start();

  bleBijwerken();

  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->setName("Smartscope");   // service-UUID niet mee adverteren: past niet in 31 bytes
  adv->setMinInterval(800);    // 800 x 0,625 ms = 500 ms
  adv->setMaxInterval(1600);   // 1 s
  adv->start();
}

// ---------------------------------------------------------------- setup / loop
void setup() {
  setCpuFrequencyMhz(80);

  pinMode(PIN_KNOP, INPUT_PULLUP);
  pinMode(PIN_LED_VOEDING, OUTPUT);
  digitalWrite(PIN_LED_VOEDING, HIGH);
  delay(5);                                         // led even laten opstarten

  prefs.begin("smartscope", false);
  laden();

  led.begin();
  ledToon();

  bleStart();

  // na wekken met de knop: wachten tot hij los is, zodat dat niet als "kort" telt
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) {
    while (digitalRead(PIN_KNOP) == LOW) delay(10);
  }
  laatsteActiviteit = millis();
}

void loop() {
  switch (leesKnop()) {
    case Knop::Kort:
      helderheid = HELDERHEDEN[(indexHelderheid() + 1) % AANTAL_HELDER];
      ledToon(); bleBijwerken(); markeerGewijzigd();
      break;
    case Knop::Dubbel: {
      uint8_t i = (indexKleur() + 1) % AANTAL_KLEUR;
      memcpy(kleur, KLEUREN[i], 3);
      ledToon(); bleBijwerken(); markeerGewijzigd();
      break;
    }
    case Knop::Lang:
      gaSlapen();
      break;
    default:
      break;
  }

  if (opslaanNodig && (int32_t)(millis() - opslaanNa) >= 0) opslaan();

  // batterij af en toe bijwerken
  static uint32_t laatsteBatt = 0;
  if (millis() - laatsteBatt > 60000) {
    laatsteBatt = millis();
    uint8_t p = batterijProcent();
    chBatt->setValue(&p, 1);
    chBatt->notify();
  }

  // automatisch uit
  if (autoUitMin > 0 && millis() - laatsteActiviteit > (uint32_t)autoUitMin * 60000UL) {
    gaSlapen();
  }

  delay(10);   // CPU laten rusten tussen knopcontroles
}
