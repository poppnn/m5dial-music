// Protocole Govee non officiel (rétro-ingénierie communautaire) : trames de 20 octets
// 0x33 <cmd> <données...> 0x00... <XOR des 19 premiers octets>. Le H7090 n'a pas de variante connue.
#include <Arduino.h>
#include <assert.h>
#include "govee.h"
#include <NimBLEDevice.h>
#include "app.h"
#include "config.h"
#include "lights.h"
#include "settings.h"

static const char* GOVEE_SVC = "00010203-0405-0607-0809-0a0b0c0d1910";
static const char* GOVEE_WR  = "00010203-0405-0607-0809-0a0b0c0d2b11";

const LedColor LED_COLORS[] = {
  {"White", 255, 255, 255}, {"Red", 255, 0, 0},     {"Orange", 255, 90, 0},
  {"Yellow", 255, 200, 0},  {"Green", 0, 255, 40},  {"Cyan", 0, 220, 255},
  {"Blue", 0, 60, 255},     {"Purple", 150, 0, 255}, {"Pink", 255, 0, 140}};
const int LED_COLOR_COUNT = sizeof(LED_COLORS) / sizeof(LED_COLORS[0]);

static NimBLEClient* goveeClient = nullptr;
static NimBLERemoteCharacteristic* goveeWr = nullptr;
static NimBLEAddress goveeAddr;
static volatile bool goveeFound = false;
static volatile bool connecting = false;  // connexion en cours dans connectTask
static volatile bool goveeKnown = false, goveeWanted = false;  // adresse déjà vue ; page LED ouverte
uint32_t goveeRetry = 0;
bool ledOn = true, ledCustom = false;
int ledWheel = WHEEL_BRI;
// Luminosité en % : le H7090 attend 0-100 (au-delà il sature : avec 0-255, seul le bas de la course agissait).
#define GOVEE_BRI_MAX 100
// La barre écrase le bas de sa plage (de 1 à ~65 la différence se voit à peine) : la luminosité choisie passe par
// une courbe x^0,4, si bien que chaque cran de la molette change la barre de façon visible sur toute la course.
// shortcut: exposant choisi d'après le ressenti (« seul le dernier tiers change ») ; à ajuster après essai.
#define GOVEE_BRI_GAMMA 0.4f
#define GOVEE_MIN_GAP_MS 60   // ~16 trames/s au plus quand on tourne la molette
#define SAVE_AFTER_MS    2000 // mémorisation NVS 2 s après le dernier changement (pas une écriture par cran)
int ledColor = 0, ledBri = 100, ledHue = 0;
static int ledBriSent = -1;
static bool colorPending = false, powerPending = false;
static uint32_t lastSend = 0, changedAt = 0;

class GoveeScanCB : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* d) override {
    if (lightsScanResult(d)) return;  // même scan pour le relais phares
    if (d->getName().find("H7090") == std::string::npos) return;  // nom annoncé : "ihoment_H7090_XXXX" / "Govee_H7090_XXXX"
    goveeAddr = d->getAddress();
    goveeKnown = true;
    if (!goveeWanted) return;  // hors de la page LED (scan de la page Phares) : adresse gardée, le scan continue
    goveeFound = true;
    NimBLEDevice::getScan()->stop();
  }
};

void goveeInit() {
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(new GoveeScanCB());
  scan->setActiveScan(true);  // le nom "..._H7090_..." est souvent dans la réponse au scan
  LedState s = ledStateLoad();
  ledColor = s.color % LED_COLOR_COUNT;
  ledHue = s.hue % 360;
  ledCustom = s.custom;
  ledBri = constrain(s.bri, 5, 100);
}

bool goveeConnected() { return goveeWr != nullptr; }
bool goveeBusy() { return connecting; }
bool goveeWaiting() { return goveeWanted && !goveeWr; }

LedColor hueColor(int hue) {
  float h = (hue % 360) / 60.f, x = 1 - fabsf(fmodf(h, 2) - 1);
  float r = 0, g = 0, b = 0;
  switch ((int)h) {
    case 0: r = 1; g = x; break;
    case 1: r = x; g = 1; break;
    case 2: g = 1; b = x; break;
    case 3: g = x; b = 1; break;
    case 4: r = x; b = 1; break;
    default: r = 1; b = x; break;
  }
  return {"Hue", (uint8_t)(r * 255), (uint8_t)(g * 255), (uint8_t)(b * 255)};
}

LedColor ledCurrent() { return ledCustom ? hueColor(ledHue) : LED_COLORS[ledColor]; }

// Luminosité à envoyer (0-GOVEE_BRI_MAX) pour une intensité 0-1 : 0 seulement à 0, sinon au moins 1.
static int barLevel(float x) {
  return x <= 0 ? 0 : max(1, (int)lroundf(GOVEE_BRI_MAX * powf(min(x, 1.f), GOVEE_BRI_GAMMA)));
}

void goveeSelfTest() {
  assert(barLevel(0) == 0 && barLevel(1e-6f) == 1 && barLevel(1) == 100 && barLevel(0.5f) > 70 && barLevel(0.5f) < 80);
}

void goveeSend(std::initializer_list<uint8_t> payload) {
  if (!goveeWr) return;
  uint8_t p[20] = {0};
  size_t i = 0;
  for (uint8_t b : payload) p[i++] = b;
  for (i = 0; i < 19; i++) p[19] ^= p[i];
  goveeWr->writeValue(p, sizeof(p), false);
}

static void sendColor(const LedColor& c) {
  goveeSend({0x33, 0x05, 0x02, c.r, c.g, c.b});  // RVB "manuel" standard Govee
  // shortcut: format RGBIC étendu envoyé aussi, ignoré par les modèles qui ne le gèrent pas ; garder le seul qui marche une fois testé sur le H7090.
  goveeSend({0x33, 0x05, 0x15, 0x01, c.r, c.g, c.b, 0, 0, 0, 0, 0, 0xFF, 0x7F});
}

bool bleClosed(const NimBLEClient* c) { return c->getConnHandle() == BLE_HS_CONN_HANDLE_NONE; }

void bleDisconnect(NimBLEClient* c) {
  c->disconnect();
  for (uint32_t t0 = millis(); !bleClosed(c) && millis() - t0 < 5000;) delay(10);
}

// Connexion + découverte des services : jusqu'à ~3 s bloquantes, faites dans une tâche à part pour que l'interface
// (glissement vers la page LED, molette) ne gèle pas.
static void connectTask(void*) {
  if (!goveeClient) {
    goveeClient = NimBLEDevice::createClient();
    goveeClient->setConnectTimeout(3000);
  }
  NimBLERemoteCharacteristic* wr = nullptr;
  if (goveeClient->connect(goveeAddr)) {
    NimBLERemoteService* s = goveeClient->getService(GOVEE_SVC);
    wr = s ? s->getCharacteristic(GOVEE_WR) : nullptr;
    if (!wr) bleDisconnect(goveeClient);  // service introuvable : sinon la barre restait prise, invisible au scan
  }
  if (wr && ledOn) {  // connectée : la barre reprend la couleur et la luminosité mémorisées
    colorPending = true;
    ledBriSent = -1;
  } else {
    ledBriSent = ledBri;  // éteinte : rien à envoyer (une luminosité pourrait la rallumer)
  }
  goveeWr = wr;
  goveeRetry = millis();
  dirty = true;
  connecting = false;
  vTaskDelete(nullptr);
}

void goveeChanged() { changedAt = stamp(millis()); }

void goveePower(bool on) {
  ledOn = on;
  powerPending = true;
  if (!on) {  // éteinte : ni couleur ni luminosité derrière (elles la rallumeraient)
    colorPending = false;
    ledBriSent = ledBri;
  }
}

bool goveeSettled() { return goveeWr && !powerPending && !colorPending && ledBri == ledBriSent; }
void goveeColorChanged() { colorPending = true; goveeChanged(); }

// Connexion / reconnexion, seulement sur la page LED (et OFF_PAGE_MS après l'avoir quittée) : le M5Dial n'a que 3
// connexions Bluetooth, le téléphone doit toujours garder la sienne. Pas de scan ailleurs : la batterie aussi.
void goveeService(bool ledPage) {
  uint32_t now = millis();
  if (changedAt && now - changedAt > SAVE_AFTER_MS) {
    changedAt = 0;
    ledStateSave({(uint8_t)ledColor, (uint16_t)ledHue, ledCustom, (uint8_t)ledBri});
  }
  static uint32_t pageAt = 0;
  static bool wasWanted = false;
  if (ledPage) pageAt = stamp(now);
  bool want = pageAt && now - pageAt < OFF_PAGE_MS;
  goveeWanted = ledPage;  // la connexion ne part que de la page : hors d'elle, arrêter le scan ne servirait à rien
  if (want && !wasWanted) goveeFound = goveeKnown;  // arrivée sur la page : adresse connue = connexion directe
  wasWanted = want;
  if (goveeWr && goveeClient && goveeClient->isConnected()) {
    // Page quittée : la place est rendue, une fois envoyés les derniers réglages
    // ou tout de suite si la page Phares attend sa connexion (une seule connexion en cours de changement à la fois)
    if ((!want || lightsWaiting()) && goveeSettled()) { goveeClient->disconnect(); return; }
    if (now - lastSend < GOVEE_MIN_GAP_MS) return;
    if (powerPending) {
      powerPending = false;
      goveeSend({0x33, 0x01, (uint8_t)ledOn});
      lastSend = now;
    } else if (colorPending) {
      colorPending = false;
      sendColor(ledCurrent());
      lastSend = now;
    } else if (ledBri != ledBriSent) {
      goveeSend({0x33, 0x04, (uint8_t)barLevel(ledBri / 100.f)});
      ledBriSent = ledBri;
      lastSend = now;
    }
    return;
  }
  if (connecting) return;
  if (goveeWr) {
    if (!bleClosed(goveeClient)) return;  // fermeture en cours : le relais attend aussi (goveeConnected())
    goveeWr = nullptr;
    dirty = true;
  }
  if (!want) { goveeFound = false; return; }
  if (!ledPage || lightsBusy() || lightsConnected()) return;  // relais d'abord déconnecté (voir lightsService)
  if (goveeFound) {
    goveeFound = false;
    connecting = true;
    if (xTaskCreate(connectTask, "govee_conn", 4096, nullptr, 1, nullptr) != pdPASS) connecting = false;
  } else if (!NimBLEDevice::getScan()->isScanning() && millis() - goveeRetry > 8000) {
    goveeRetry = millis();
    NimBLEDevice::getScan()->start(4000, false);  // asynchrone : l'UI continue de tourner
  }
}
