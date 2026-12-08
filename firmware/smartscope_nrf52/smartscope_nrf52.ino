// SmartScope – firmware voor de Seeed XIAO nRF52840 Sense, bediening via Bluetooth (BLE)
//
// Werking
//   - Druk op het knopje: de fiber licht op voor de ingestelde LICHTDUUR.
//   - Elke volgende druk TELT de lichtduur op bij de tijd die nog rest
//     (nog 41 s + druk bij duur 120 s = 161 s). Maximum 30 minuten.
//   - Bij elke verlenging dooft de led heel even (knipoog) als bevestiging.
//   - Tijd op -> led uit -> de XIAO gaat helemaal uit (System OFF, enkele µA).
//     Het knopje zet hem weer aan. Is de gsm nog verbonden, dan wacht hij tot
//     de gsm loskoppelt (of maximaal WACHT_VERBONDEN_S seconden).
//   - Kanteling: de ingebouwde kantelsensor (LSM6DS3TR-C) meet hoe scheef je de boog
//     houdt. Binnen de speling = mikpuntkleur, te ver links/rechts = eigen kleur,
//     eventueel knipperend. "Nulpunt instellen" maakt je eigen houding 0°.
//   - Meerdere scopes: elke scope heeft een unieke naam (SmartScope-XXXX) die je in de
//     pagina kunt wijzigen, bv. "Scope Kurt". De eerste gsm die verbindt wordt de eigenaar;
//     andere gsm's kunnen niets veranderen. Nieuwe gsm koppelen: houd het knopje
//     KOPPEL_DRUK_S seconden ingedrukt (led knippert 3x blauw) en verbind binnen 60 s.
//   - Mikpuntkleur, helderheid, lichtduur en kanteling stel je in met smartscope_ble.html
//     (Bluefy op iPhone, Chrome op Android/pc). Ze blijven bewaard in de scope.
//
// Installeren in de Arduino IDE
//   - Bordbeheer: "Seeed nRF52 Boards" (NIET de "mbed-enabled" versie)
//     URL bij Voorkeuren: https://files.seeedstudio.com/arduino/package_seeeduino_boards_index.json
//   - Board: "Seeed XIAO nRF52840 Sense"
//   - Bibliotheken: "Adafruit NeoPixel" en "Adafruit SPIFlash"
//     (Bluefruit, LittleFS en Wire zitten al in het bordpakket; de kantelsensor
//      wordt rechtstreeks aangesproken, daar is geen extra bibliotheek voor nodig)

#include <Arduino.h>
#include <bluefruit.h>
#include <Adafruit_NeoPixel.h>
#include <Adafruit_LittleFS.h>
#include <InternalFileSystem.h>
#include <Wire.h>
using namespace Adafruit_LittleFS_Namespace;

// =====================================================================
//  AANSLUITINGEN – hier aanpassen als je anders soldeert
//  (op de nRF52840 mag elke pin D0..D10 gebruikt worden, ook voor het knopje)
// =====================================================================
#define PIN_KNOP      D1   // knopje tussen D1 en GND (interne pull-up)
#define PIN_LED_VDD   -1   // led aan 3V3: via een pin zakt de spanning tot ~2,4 V en dan werkt de data niet.
                           // Zet op -1 als de led rechtstreeks aan 3V3 hangt.
#define PIN_LED_DIN   D3  // data-ingang (DIN) van het ledje
#define BATTERIJ_METEN 1   // ingebouwde batterijmeting van de XIAO gebruiken (geen extra draden)
#define FLASH_SLAPEN   1   // externe flash-chip ook laten slapen (scheelt ~15 µA in rust)

// Kantelsensor: welke as van de XIAO wijst langs de zichtlijn (door de koker)?
// Ligt de XIAO met de USB naar de schutter, dan is dat de Y-as.
#define ZICHTAS        'X' // 'X', 'Y' of 'Z'
#define KANTEL_TEKEN   -1   // zet op -1 als links en rechts omgewisseld zijn

// =====================================================================
//  INSTELLINGEN
// =====================================================================
#define BLE_NAAM            "SmartScope"
#define MAX_REST_S          (30UL * 60UL)  // nooit meer dan 30 min licht na elkaar
#define DUUR_MIN_S          10
#define DUUR_MAX_S          300
#define MAX_HELDER          40             // %, de led hangt aan een pin: niet voluit sturen
#define KNIPOOG             true           // led even uit bij elke verlenging
#define KNIPOOG_MS          80
#define WACHT_VERBONDEN_S   120            // licht uit maar gsm verbonden: max zo lang wakker
#define LAGE_BAT_PROCENT    15             // daaronder: 2x oranje knipperen bij het opstarten
#define KNIPPER_MS          125            // knipperen bij afwijking
#define LIVE_MS             250            // zo vaak kanteling/resttijd naar de gsm
#define KOPPEL_DRUK_S       5              // zo lang het knopje indrukken om een nieuwe gsm te koppelen
#define KOPPEL_VENSTER_S    60             // daarna zo lang wachten op de nieuwe gsm
#define VREEMDE_GSM_S       10             // vreemde gsm zonder juiste sleutel: na zo lang loskoppelen

// eigen UUID's (moeten gelijk zijn aan die in smartscope_ble.html)
//   dienst  5c0e0001-7a1b-4c3e-9d2f-5ca0be5c0e01
//   live    5c0e0002-...   lezen + meldingen: "rest,bat,afwijking,eigenaar" (bv. "41,82,-1.3,1")
//   cmd     5c0e0003-...   schrijven: eerst "sleutel=<16 hex>" (vast per gsm), dan
//                          "mik=19FF3C" "hel=8" "duur=120" "spel=2.0" "li=FF140F"
//                          "re=194BFF" "kn=1" "nul" "aan" "uit" "naam=Scope Kurt"
//   inst    5c0e0004-...   lezen: "mik,hel,duur,nul,spel,li,re,kn,naam"
// (Bluefruit wil de bytes in omgekeerde volgorde)
#define UUID_BYTES(x) 0x01,0x0e,0x5c,0xbe,0xa0,0x5c,0x2f,0x9d,0x3e,0x4c,0x1b,0x7a,x,0x00,0x0e,0x5c
const uint8_t UUID_DIENST[16] = { UUID_BYTES(0x01) };
const uint8_t UUID_STATUS[16] = { UUID_BYTES(0x02) };
const uint8_t UUID_CMD[16]    = { UUID_BYTES(0x03) };
const uint8_t UUID_INST[16]   = { UUID_BYTES(0x04) };

// =====================================================================

Adafruit_NeoPixel led(1, PIN_LED_DIN, NEO_GRB + NEO_KHZ800);
BLEService        dienst(UUID_DIENST);
BLECharacteristic chStatus(UUID_STATUS);
BLECharacteristic chCmd(UUID_CMD);
BLECharacteristic chInst(UUID_INST);

// ---- bewaarde instellingen ----
struct Instellingen {
  uint32_t magic; uint32_t mik; int32_t hel; int32_t duur;
  float nul; float spel; uint32_t li; uint32_t re; int32_t kn;
  char naam[21];      // eigen naam, leeg = SmartScope-XXXX
  char sleutel[17];   // sleutel van de eigenaar-gsm, leeg = nog geen eigenaar
};
// standaard: groen, 8 %, 60 s, nulpunt 0°, speling ±1°, links rood, rechts blauw, niet knipperen
Instellingen cfg = { 0x5C0E0003, 0x19FF3C, 40, 60, 0.0, 1.0, 0xFF140F, 0x194BFF, 0, "", "" };
char standaardNaam[20];   // SmartScope-XXXX, uit het unieke chipnummer
const char* CFG_BESTAND = "/smartscope.cfg";

// ---- toestand ----
bool          licht = false;
unsigned long lichtTot = 0;
unsigned long knipoogTot = 0;
volatile bool verbonden = false;
volatile unsigned long laatsteBle = 0;
volatile bool statusVernieuwen = false;
volatile bool cmdVerleng = false, cmdUit = false, cmdZorgAan = false, cmdBewaar = false, cmdNul = false;
volatile bool eigenaar = false;        // huidige verbinding heeft de juiste sleutel
volatile unsigned long verbondenSinds = 0;
volatile uint16_t verbinding = 0;
unsigned long koppelTot = 0;           // koppelmodus actief tot dit tijdstip
bool          imuOk = false;
float         hoek = 0;          // gefilterde kanteling (graden, ten opzichte van de XIAO)
unsigned long bewaarNa = 0;

// ---------------------------------------------------------------- opslag
void laad() {
  File f(InternalFS);
  if (f.open(CFG_BESTAND, FILE_O_READ)) {
    Instellingen c;
    if (f.read((uint8_t*)&c, sizeof(c)) == sizeof(c) && c.magic == cfg.magic) cfg = c;
    f.close();
  }
  cfg.hel  = constrain(cfg.hel, 1, MAX_HELDER);
  cfg.duur = constrain(cfg.duur, DUUR_MIN_S, DUUR_MAX_S);
  cfg.spel = constrain(cfg.spel, 0.2f, 5.0f);
  cfg.naam[sizeof(cfg.naam) - 1] = 0;
  cfg.sleutel[sizeof(cfg.sleutel) - 1] = 0;
}
const char* scopeNaam() { return cfg.naam[0] ? cfg.naam : standaardNaam; }
void bewaar() {
  InternalFS.remove(CFG_BESTAND);
  File f(InternalFS);
  if (f.open(CFG_BESTAND, FILE_O_WRITE)) { f.write((uint8_t*)&cfg, sizeof(cfg)); f.close(); }
}

// ---------------------------------------------------------------- kantelsensor
// LSM6DS3TR-C op de interne I2C-bus (Wire1), adres 0x6A, voeding via PIN_LSM6DS3TR_C_POWER
const uint8_t IMU_ADRES = 0x6A;
void imuSchrijf(uint8_t reg, uint8_t v) {
  Wire1.beginTransmission(IMU_ADRES); Wire1.write(reg); Wire1.write(v); Wire1.endTransmission();
}
bool imuLees(uint8_t reg, uint8_t* buf, uint8_t n) {
  Wire1.beginTransmission(IMU_ADRES); Wire1.write(reg);
  if (Wire1.endTransmission(false) != 0) return false;
  if (Wire1.requestFrom(IMU_ADRES, n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire1.read();
  return true;
}
void imuStart() {
  pinMode(PIN_LSM6DS3TR_C_POWER, OUTPUT_H0H1);
  digitalWrite(PIN_LSM6DS3TR_C_POWER, HIGH);
  delay(20);
  Wire1.begin();
  uint8_t id = 0;
  imuOk = imuLees(0x0F, &id, 1) && (id == 0x6A || id == 0x69);   // WHO_AM_I
  if (!imuOk) { Serial.println("Kantelsensor niet gevonden"); return; }
  imuSchrijf(0x12, 0x44);   // CTRL3_C: block data update + auto-increment
  imuSchrijf(0x10, 0x30);   // CTRL1_XL: versnellingsmeter 52 Hz, ±2 g
  imuSchrijf(0x11, 0x00);   // CTRL2_G: gyroscoop uit (spaart stroom)
  delay(30);
}
void imuStop() {
  if (imuOk) imuSchrijf(0x10, 0x00);   // versnellingsmeter uit
  Wire1.end();
  digitalWrite(PIN_LSM6DS3TR_C_POWER, LOW);
}
// kanteling = draaiing rond de zichtlijn, uit de zwaartekracht in de twee andere assen
void imuMeet() {
  if (!imuOk) return;
  uint8_t b[6];
  if (!imuLees(0x28, b, 6)) return;
  float ax = (int16_t)(b[0] | b[1] << 8), ay = (int16_t)(b[2] | b[3] << 8), az = (int16_t)(b[4] | b[5] << 8);
  float h;
#if ZICHTAS == 'X'
  h = atan2f(ay, az);
#elif ZICHTAS == 'Z'
  h = atan2f(ax, ay);
#else
  h = atan2f(ax, az);
#endif
  h = h * 57.2958f * KANTEL_TEKEN;
  // zacht filteren, zonder te springen rond ±180°
  float d = h - hoek;
  while (d > 180) d -= 360;
  while (d < -180) d += 360;
  hoek += d * 0.25f;
  if (hoek > 180) hoek -= 360;
  if (hoek < -180) hoek += 360;
}
float afwijking() {
  float a = hoek - cfg.nul;
  while (a > 180) a -= 360;
  while (a < -180) a += 360;
  return a;
}

// ---------------------------------------------------------------- led
void ledVoeding(bool aan) {
#if PIN_LED_VDD >= 0
  pinMode(PIN_LED_VDD, OUTPUT_H0H1);   // "high drive": de pin levert meer stroom
  digitalWrite(PIN_LED_VDD, aan ? HIGH : LOW);
  if (aan) delay(2);
#endif
}

void zet(uint32_t rgb, float factor = 1.0) {
  uint8_t r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
  float f = cfg.hel / 100.0 * factor;
  led.setPixelColor(0, led.Color(r * f, g * f, b * f));
  led.show();
}

// ---------------------------------------------------------------- lichtduur
unsigned long restMs() {
  if (!licht) return 0;
  long r = (long)(lichtTot - millis());
  return r > 0 ? (unsigned long)r : 0;
}

// Knopdruk of "Licht aan" op de gsm: ingestelde duur optellen bij wat nog rest.
void verleng() {
  unsigned long rest = restMs();
  unsigned long nieuw = rest + (unsigned long)cfg.duur * 1000UL;
  if (nieuw > MAX_REST_S * 1000UL) nieuw = MAX_REST_S * 1000UL;
  if (rest > 0 && KNIPOOG) knipoogTot = millis() + KNIPOOG_MS;
  licht = true;
  lichtTot = millis() + nieuw;
  statusVernieuwen = true;
  Serial.printf("Licht aan, nog %lu s\n", nieuw / 1000UL);
}

// Instelling gewijzigd via de gsm: aan als hij uit was, maar niet verlengen.
void zorgAan() {
  if (restMs() == 0) { licht = true; lichtTot = millis() + (unsigned long)cfg.duur * 1000UL; }
  statusVernieuwen = true;
}

void updateLed() {
  if (licht && restMs() == 0) { licht = false; statusVernieuwen = true; Serial.println("Licht uit"); }
  if (!licht || (long)(knipoogTot - millis()) > 0) { zet(0, 0); return; }
  float a = afwijking();
  if (!imuOk || fabsf(a) <= cfg.spel) { zet(cfg.mik); return; }
  uint32_t k = a > 0 ? cfg.li : cfg.re;    // zelfde richting als de wifi-testversie
  float f = 1.0;
  if (cfg.kn) f = (millis() / KNIPPER_MS) % 2 ? 1.0 : 0.15;
  zet(k, f);
}

// ---------------------------------------------------------------- batterij
int batterijProcent() {
#if BATTERIJ_METEN
  // XIAO nRF52840: deler 1M/510k op P0.31, ingeschakeld als P0.14 LAAG is.
  // P0.14 blijft altijd LAAG (Seeed: anders kan P0.31 beschadigen tijdens het laden).
  analogReadResolution(12);
  uint32_t som = 0;
  for (int i = 0; i < 8; i++) som += analogRead(PIN_VBAT);
  float v = som / 8.0 / 4095.0 * 3.6 * (1510.0 / 510.0);
  int p = (int)((v - 3.30) / (4.15 - 3.30) * 100.0);   // eenvoudige LiPo-curve
  return constrain(p, 0, 100);
#else
  return -1;
#endif
}

// ---------------------------------------------------------------- Bluetooth
// getal met 1 decimaal als tekst, zonder printf-float (bv. -0.4 of 12.3)
const char* dec1(float v, char* out) {
  long t = lroundf(v * 10);
  snprintf(out, 8, "%s%ld.%ld", t < 0 ? "-" : "", labs(t) / 10, labs(t) % 10);
  return out;
}

// live: "rest,bat,afwijking" – kort genoeg voor één Bluetooth-pakketje (max 20 tekens)
void stuurStatus() {
  unsigned long r = restMs();
  char a[8], buf[24];
  int n = snprintf(buf, sizeof(buf), "%lu,%d,%s,%d", r ? (r + 999) / 1000 : 0UL,
                   batterijProcent(), dec1(imuOk ? afwijking() : 0, a), eigenaar ? 1 : 0);
  chStatus.write(buf, n);
  if (verbonden) chStatus.notify(buf, n);
}

// instellingen: "mik,hel,duur,nul,spel,li,re,kn,naam" (alleen lezen; de gsm leest na elke wijziging)
void zetInstellingen() {
  char nul[8], spel[8], buf[100];
  int n = snprintf(buf, sizeof(buf), "%06lX,%ld,%ld,%s,%s,%06lX,%06lX,%d,%s",
                   (unsigned long)(cfg.mik & 0xFFFFFF), (long)cfg.hel, (long)cfg.duur,
                   dec1(cfg.nul, nul), dec1(cfg.spel, spel),
                   (unsigned long)(cfg.li & 0xFFFFFF), (unsigned long)(cfg.re & 0xFFFFFF), (int)cfg.kn, scopeNaam());
  chInst.write(buf, n);
}

// Commando's van de gsm (tekst):  mik=19FF3C  hel=8  duur=120  aan  uit
void bijSchrijven(uint16_t conn, BLECharacteristic* chr, uint8_t* data, uint16_t len) {
  char s[40];
  len = min<uint16_t>(len, sizeof(s) - 1);
  memcpy(s, data, len); s[len] = 0;
  laatsteBle = millis();
  char* is = strchr(s, '=');
  const char* v = is ? is + 1 : "";
  if (is) *is = 0;

  // eerst de sleutel van de gsm controleren
  if (!strcmp(s, "sleutel")) {
    bool koppelen = cfg.sleutel[0] == 0 || (koppelTot && (long)(koppelTot - millis()) > 0);
    if (koppelen && strlen(v) >= 8) {               // nieuwe eigenaar
      strncpy(cfg.sleutel, v, sizeof(cfg.sleutel) - 1);
      cfg.sleutel[sizeof(cfg.sleutel) - 1] = 0;
      koppelTot = 0; cmdBewaar = true;
    }
    eigenaar = cfg.sleutel[0] && !strncmp(v, cfg.sleutel, sizeof(cfg.sleutel) - 1);
    statusVernieuwen = true;
    return;
  }
  if (!eigenaar) return;                            // vreemde gsm: niets veranderen

  if      (!strcmp(s, "naam")) {                    // geen komma's, max 20 tekens
    strncpy(cfg.naam, v, sizeof(cfg.naam) - 1); cfg.naam[sizeof(cfg.naam) - 1] = 0;
    for (char* c = cfg.naam; *c; c++) if (*c == ',') *c = ' ';
    cmdBewaar = true;                               // nieuwe naam zichtbaar na herstart
  }
  else if (!strcmp(s, "mik"))  { cfg.mik = strtoul(v, nullptr, 16) & 0xFFFFFF; cmdBewaar = true; cmdZorgAan = true; }
  else if (!strcmp(s, "hel"))  { cfg.hel = constrain(atoi(v), 1, MAX_HELDER); cmdBewaar = true; cmdZorgAan = true; }
  else if (!strcmp(s, "duur")) { cfg.duur = constrain(atoi(v), DUUR_MIN_S, DUUR_MAX_S); cmdBewaar = true; }
  else if (!strcmp(s, "spel")) { cfg.spel = constrain((float)atof(v), 0.2f, 5.0f); cmdBewaar = true; }
  else if (!strcmp(s, "li"))   { cfg.li = strtoul(v, nullptr, 16) & 0xFFFFFF; cmdBewaar = true; }
  else if (!strcmp(s, "re"))   { cfg.re = strtoul(v, nullptr, 16) & 0xFFFFFF; cmdBewaar = true; }
  else if (!strcmp(s, "kn"))   { cfg.kn = atoi(v) ? 1 : 0; cmdBewaar = true; }
  else if (!strcmp(s, "nul"))  { cmdNul = true; }
  else if (!strcmp(s, "aan"))  { cmdVerleng = true; }
  else if (!strcmp(s, "uit"))  { cmdUit = true; }
  statusVernieuwen = true;
}

void bijVerbinden(uint16_t conn) {
  verbonden = true; eigenaar = false; verbinding = conn;
  verbondenSinds = laatsteBle = millis(); statusVernieuwen = true;
}
void bijLoskoppelen(uint16_t conn, uint8_t reden) { verbonden = false; eigenaar = false; laatsteBle = millis(); }

void startBle() {
  Bluefruit.configPrphBandwidth(BANDWIDTH_MAX);   // grotere pakketjes toelaten
  Bluefruit.begin();
  Bluefruit.setTxPower(0);          // 0 dBm: ruim genoeg op een paar meter
  Bluefruit.setName(scopeNaam());
  Bluefruit.autoConnLed(false);     // het blauwe ledje op het bordje uit laten
  Bluefruit.Periph.setConnectCallback(bijVerbinden);
  Bluefruit.Periph.setDisconnectCallback(bijLoskoppelen);

  dienst.begin();
  chStatus.setProperties(CHR_PROPS_READ | CHR_PROPS_NOTIFY);
  chStatus.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
  chStatus.setMaxLen(24);
  chStatus.begin();
  chCmd.setProperties(CHR_PROPS_WRITE | CHR_PROPS_WRITE_WO_RESP);
  chCmd.setPermission(SECMODE_NO_ACCESS, SECMODE_OPEN);
  chCmd.setMaxLen(40);
  chCmd.setWriteCallback(bijSchrijven);
  chCmd.begin();
  chInst.setProperties(CHR_PROPS_READ);
  chInst.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
  chInst.setMaxLen(100);
  chInst.begin();
  zetInstellingen();

  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addService(dienst);
  Bluefruit.ScanResponse.addName();
  Bluefruit.Advertising.restartOnDisconnect(true);
  Bluefruit.Advertising.setInterval(800, 1600);   // 500–1000 ms (eenheden van 0,625 ms)
  Bluefruit.Advertising.setFastTimeout(5);
  Bluefruit.Advertising.start(0);                 // blijven adverteren tot hij uitgaat
  stuurStatus();
}

// ---------------------------------------------------------------- uit
#if FLASH_SLAPEN
#include <Adafruit_SPIFlash.h>
Adafruit_FlashTransport_QSPI flashTransport;
#endif

void gaUit() {
  Serial.println("Uit – het knopje zet de scope weer aan");
  Serial.flush();
  zet(0, 0);
  delay(5);
  // led spanningsloos; de pinnen houden hun stand in System OFF
  pinMode(PIN_LED_DIN, OUTPUT); digitalWrite(PIN_LED_DIN, LOW);
  ledVoeding(false);
  imuStop();
#if FLASH_SLAPEN
  flashTransport.begin();
  flashTransport.runCommand(0xB9);   // flash-chip: deep power-down
  flashTransport.end();
#endif
  // wachten tot het knopje los is, anders gaat hij meteen weer aan
  while (digitalRead(PIN_KNOP) == LOW) delay(10);
  delay(50);
  systemOff(PIN_KNOP, LOW);          // wakker (= herstart) als het knopje LAAG wordt
}

// ---------------------------------------------------------------- start
void setup() {
  Serial.begin(115200);
  pinMode(PIN_KNOP, INPUT_PULLUP);
#if BATTERIJ_METEN
  pinMode(VBAT_ENABLE, OUTPUT); digitalWrite(VBAT_ENABLE, LOW);
#endif

  InternalFS.begin();
  laad();
  snprintf(standaardNaam, sizeof(standaardNaam), "%s-%04lX", BLE_NAAM,
           (unsigned long)(NRF_FICR->DEVICEADDR[0] & 0xFFFF));   // uniek per chip
  imuStart();
  for (int i = 0; i < 12; i++) { imuMeet(); delay(20); }   // filter vullen

  ledVoeding(true);
  led.begin();
  zet(0, 0);

  int bat = batterijProcent();
  if (bat >= 0 && bat < LAGE_BAT_PROCENT) {          // lage batterij: 2x oranje
    for (int i = 0; i < 2; i++) { zet(0xFF6E00); delay(250); zet(0, 0); delay(250); }
  }

  verleng();      // aangezet met het knopje (of batterij aangesloten): licht aan
  startBle();
}

// ---------------------------------------------------------------- lus
void loop() {
  // knopje (ontdenderd)
  static bool vorige = HIGH;
  static unsigned long ingedruktSinds = 0;
  bool nu = digitalRead(PIN_KNOP);
  if (vorige == HIGH && nu == LOW) {
    delay(25);
    if (digitalRead(PIN_KNOP) == LOW) { verleng(); ingedruktSinds = millis(); }
  }
  if (nu == HIGH) ingedruktSinds = 0;
  // lang indrukken: koppelmodus voor een nieuwe gsm
  if (ingedruktSinds && millis() - ingedruktSinds >= KOPPEL_DRUK_S * 1000UL) {
    ingedruktSinds = 0;
    koppelTot = millis() + KOPPEL_VENSTER_S * 1000UL;
    if (verbonden && !eigenaar) Bluefruit.disconnect(verbinding);   // vreemde gsm eruit
    for (int i = 0; i < 3; i++) { zet(0x194BFF); delay(150); zet(0, 0); delay(150); }
    if (restMs() < KOPPEL_VENSTER_S * 1000UL) { licht = true; lichtTot = millis() + KOPPEL_VENSTER_S * 1000UL; }
    Serial.println("Koppelmodus: verbind binnen 60 s met de nieuwe gsm");
  }
  vorige = nu;

  // vreemde gsm zonder juiste sleutel: na VREEMDE_GSM_S loskoppelen
  if (verbonden && !eigenaar && millis() - verbondenSinds > VREEMDE_GSM_S * 1000UL) {
    Bluefruit.disconnect(verbinding);
    verbondenSinds = millis();
  }

  // commando's van de gsm
  if (cmdVerleng) { cmdVerleng = false; verleng(); }
  if (cmdZorgAan) { cmdZorgAan = false; zorgAan(); }
  if (cmdUit)     { cmdUit = false; licht = false; statusVernieuwen = true; }
  if (cmdNul)     { cmdNul = false; cfg.nul = hoek; cmdBewaar = true; zorgAan(); }
  if (cmdBewaar)  { cmdBewaar = false; zetInstellingen(); bewaarNa = millis() + 1500; }   // flash pas na het schuiven
  if (bewaarNa && (long)(millis() - bewaarNa) >= 0) { bewaarNa = 0; bewaar(); }

  static unsigned long laatsteMeting = 0;
  if (millis() - laatsteMeting >= 20) { laatsteMeting = millis(); imuMeet(); }
  updateLed();

  // status naar de gsm: bij elke wijziging en elke LIVE_MS zolang verbonden
  static unsigned long laatsteStatus = 0;
  if (statusVernieuwen || (verbonden && millis() - laatsteStatus >= LIVE_MS)) {
    statusVernieuwen = false; laatsteStatus = millis();
    stuurStatus();
  }

  // uit als het licht uit is en niemand meer verbonden is
  if (!licht && !bewaarNa) {
    bool gsmBezig = verbonden && (millis() - laatsteBle) < WACHT_VERBONDEN_S * 1000UL;
    if (!gsmBezig) gaUit();
  }

  delay(10);   // tussendoor slaapt de nRF52 vanzelf (FreeRTOS idle)
}
