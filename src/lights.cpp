// Client BLE du relais phares (headlights/src/main.cpp) : même schéma que govee.cpp (scan sur la page seulement,
// connexion dans une tâche à part pour ne pas geler l'interface).
#ifdef TARGET_HEADLIGHTS
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <mutex>
#include "lights.h"
#include "app.h"

// Mêmes UUID que le relais
static const char* SVC_UUID = "6a3e0001-1f5b-4c4e-9a63-0e1c5d2b7f10";
static const char* MODE_UUID = "6a3e0002-1f5b-4c4e-9a63-0e1c5d2b7f10";   // écriture : 1 octet, mode 0..3
static const char* NAMES_UUID = "6a3e0003-1f5b-4c4e-9a63-0e1c5d2b7f10";  // "nom\nnom\nnom\nnom" ("" = vide)

static NimBLEClient* client = nullptr;
static NimBLERemoteCharacteristic* modeChr = nullptr;
static NimBLEAddress addr;
static volatile bool found = false, connecting = false;
static uint32_t retryAt = 0;
static std::mutex mtx;
static std::string names[LIGHT_MODES];

static void setNames(const std::string& v) {  // tâche BLE (notification) ou tâche de connexion
  std::lock_guard<std::mutex> lock(mtx);
  size_t p = 0;
  for (int i = 0; i < LIGHT_MODES; i++) {
    size_t e = v.find('\n', p);
    names[i] = p <= v.size() ? v.substr(p, e == std::string::npos ? std::string::npos : e - p) : "";
    p = e == std::string::npos ? v.size() + 1 : e + 1;
  }
  dirty = true;
}

bool lightsScanResult(const NimBLEAdvertisedDevice* d) {
  if (!d->isAdvertisingService(NimBLEUUID(SVC_UUID))) return false;
  addr = d->getAddress();
  found = true;
  NimBLEDevice::getScan()->stop();
  return true;
}

bool lightsConnected() { return modeChr != nullptr; }
bool lightsBusy() { return connecting; }

std::string lightsName(int mode) {
  std::lock_guard<std::mutex> lock(mtx);
  return mode >= 0 && mode < LIGHT_MODES ? names[mode] : "";
}

bool lightsSend(int mode) {
  if (!modeChr || lightsName(mode).empty()) return false;
  uint8_t m = mode;
  return modeChr->writeValue(&m, 1, true);  // avec réponse : le relais a bien reçu
}

static void connectTask(void*) {
  if (!client) {
    client = NimBLEDevice::createClient();
    client->setConnectTimeout(3000);
  }
  NimBLERemoteCharacteristic* mc = nullptr;
  if (client->connect(addr)) {
    NimBLERemoteService* s = client->getService(SVC_UUID);
    NimBLERemoteCharacteristic* nc = s ? s->getCharacteristic(NAMES_UUID) : nullptr;
    mc = s ? s->getCharacteristic(MODE_UUID) : nullptr;
    if (nc) {
      setNames(nc->readValue());
      nc->subscribe(true, [](NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) { setNames(std::string((char*)d, n)); });
    }
    if (!mc) client->disconnect();
  }
  modeChr = mc;
  retryAt = millis();
  dirty = true;
  connecting = false;
  vTaskDelete(nullptr);
}

void lightsService(bool lightsPage) {
  if (modeChr && client && client->isConnected()) return;
  if (connecting) return;
  if (modeChr) { modeChr = nullptr; dirty = true; }  // relais perdu (hors de portée, coupé, ou il a refusé ce M5Dial)
  if (found) {
    found = false;
    connecting = true;
    if (xTaskCreate(connectTask, "lights_conn", 4096, nullptr, 1, nullptr) != pdPASS) connecting = false;
  } else if (lightsPage && !NimBLEDevice::getScan()->isScanning() && millis() - retryAt > 5000) {
    retryAt = millis();
    NimBLEDevice::getScan()->start(4000, false);
  }
}
#endif
