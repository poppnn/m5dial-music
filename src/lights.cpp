// Client BLE du relais phares (headlights/src/main.cpp) : même schéma que govee.cpp (scan sur la page seulement,
// connexion dans une tâche à part pour ne pas geler l'interface).
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <algorithm>
#include <mutex>
#include "lights.h"
#include "app.h"
#include "config.h"
#include "govee.h"

// Mêmes UUID que le relais
static const char* SVC_UUID = "6a3e0001-1f5b-4c4e-9a63-0e1c5d2b7f10";
static const char* MODE_UUID = "6a3e0002-1f5b-4c4e-9a63-0e1c5d2b7f10";   // écriture : 1 octet, mode 0..LIGHT_MODES-1
static const char* NAMES_UUID = "6a3e0003-1f5b-4c4e-9a63-0e1c5d2b7f10";  // "nom\nnom\nnom\nnom" ("" = vide)

static NimBLEClient* client = nullptr;
static NimBLERemoteCharacteristic* modeChr = nullptr;
static NimBLEAddress addr;
static volatile bool found = false, connecting = false;
static volatile bool known = false, wanted = false;  // adresse déjà vue ; page Phares ouverte
static uint32_t retryAt = 0;
static std::mutex mtx;
static std::string names[LIGHT_MODES];
static std::string namesRaw, relayVer;  // sous mtx
static volatile int pendingMode = -1;   // scène : mode à envoyer dès la connexion
static int sentMode = -2;               // -2 : pas encore lu en NVS

// Découpe "nom\nnom..." (autant de noms que le relais a d'emplacements ; les autres sont vides). Sous mtx.
static void splitNames(const std::string& v) {
  size_t p = 0;
  for (int i = 0; i < LIGHT_MODES; i++) {
    size_t e = v.find('\n', p);
    names[i] = p <= v.size() ? v.substr(p, e == std::string::npos ? std::string::npos : e - p) : "";
    p = e == std::string::npos ? v.size() + 1 : e + 1;
  }
}

static void loadNames() {  // sous mtx : noms gardés depuis la dernière connexion
  static bool loaded = false;
  if (loaded) return;
  loaded = true;
  Preferences p;
  p.begin("relay", true);
  namesRaw = p.getString("names", "").c_str();
  p.end();
  splitNames(namesRaw);
}

static void setNames(const std::string& v) {  // tâche BLE (notification) ou tâche de connexion
  std::lock_guard<std::mutex> lock(mtx);
  loadNames();
  splitNames(v);
  if (v != namesRaw) {  // écrit seulement quand ils changent
    namesRaw = v;
    Preferences p;
    p.begin("relay", false);
    p.putString("names", v.c_str());
    p.end();
  }
  dirty = true;
}

bool lightsScanResult(const NimBLEAdvertisedDevice* d) {
  if (!d->isAdvertisingService(NimBLEUUID(SVC_UUID))) return false;
  addr = d->getAddress();
  known = true;
  if (!wanted) return true;  // hors de la page Phares (scan de la page LED) : adresse gardée, le scan continue pour les LED
  found = true;
  NimBLEDevice::getScan()->stop();
  return true;
}

bool lightsConnected() { return modeChr != nullptr; }
bool lightsBusy() { return connecting; }
bool lightsWaiting() { return wanted && !modeChr; }

std::string lightsName(int mode) {
  std::lock_guard<std::mutex> lock(mtx);
  loadNames();
  return mode >= 0 && mode < LIGHT_MODES ? names[mode] : "";
}

std::string lightsVersion() {
  std::lock_guard<std::mutex> lock(mtx);
  return relayVer;
}

int lightsSent() {
  if (sentMode == -2) {
    Preferences p;
    p.begin("relay", true);
    sentMode = p.getChar("sent", -1);
    p.end();
  }
  return sentMode;
}

bool lightsSend(int mode) {
  if (!modeChr || !client->isConnected() || lightsName(mode).empty()) return false;
  uint8_t m = mode;
  if (!modeChr->writeValue(&m, 1, true)) return false;  // avec réponse : le relais a bien reçu
  if (lightsSent() != mode) {  // les ampoules ne renvoient pas leur état : le dernier envoi est gardé
    sentMode = mode;
    Preferences p;
    p.begin("relay", false);
    p.putChar("sent", mode);
    p.end();
  }
  return true;
}

static volatile int pendingOk = -1;  // dernier envoi différé : -1 pas encore tenté, 0 refusé, 1 reçu
void lightsSendLater(int mode) { pendingOk = -1; pendingMode = mode; }
int lightsPendingResult() { return pendingOk; }
bool lightsPending() { return pendingMode >= 0; }

// ---------- mise à jour du relais ----------
static const char* VER_UUID = "6a3e0004-1f5b-4c4e-9a63-0e1c5d2b7f10";  // lecture : version du relais
static const char* OTA_UUID = "6a3e0005-1f5b-4c4e-9a63-0e1c5d2b7f10";  // 'B' + taille, 'D' + données, 'E' ; lecture : résultat
static volatile float progress = -1;
static std::string status;  // sous mtx
static uint32_t statusAt = 0;
static bool tried = false;  // un essai par démarrage : un échec ne boucle pas

const esp_partition_t* lightsImagePart() {
  return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t)0x40, "bootanim");
}

std::string lightsImageVersion() {
  Preferences p;
  p.begin("relayimg", true);
  std::string v = p.getUInt("size", 0) ? p.getString("ver", "").c_str() : "";
  p.end();
  return v;
}

void lightsImageSave(uint32_t size, const std::string& ver) {
  Preferences p;
  p.begin("relayimg", false);
  p.putUInt("size", size);
  p.putString("ver", ver.c_str());
  p.end();
}

float lightsUpdateProgress() { return progress; }

std::string lightsUpdateStatus() {
  std::lock_guard<std::mutex> lock(mtx);
  return millis() - statusAt < 6000 ? status : "";
}

static void setStatus(const std::string& s) {
  std::lock_guard<std::mutex> lock(mtx);
  status = s;
  statusAt = millis();
  dirty = true;
}

// Rang d'une version du relais : "r8" -> 8 (nombre de commits, voir le CI) ; "dev" (compilée à la main) : jamais
// remplacée ; autre ("1.x", d'avant cette numérotation) : toujours.
static int relayRank(const std::string& v) { return v == "dev" ? INT_MAX : v[0] == 'r' ? atoi(v.c_str() + 1) : 0; }

void lightsSelfTest() {
  assert(relayRank("r10") > relayRank("r9") && relayRank("r1") > relayRank("1.4.0") && relayRank("dev") > relayRank("r99"));
  assert(relayRank("") == 0);
}

// Envoie l'image gardée si le relais a une version plus ancienne. "" = rien à faire ou réussi, sinon l'erreur.
static std::string sendImage(NimBLERemoteService* s) {
  std::string ver = lightsImageVersion();
  if (ver.empty() || tried) return "";
  NimBLERemoteCharacteristic* vc = s->getCharacteristic(VER_UUID);
  NimBLERemoteCharacteristic* oc = s->getCharacteristic(OTA_UUID);
  if (vc && oc && relayRank(vc->readValue()) >= relayRank(ver)) return "";  // déjà à jour, ou plus récent
  tried = true;
  if (!vc || !oc) return "update by USB";  // relais d'avant la mise à jour en Bluetooth
  Preferences p;
  p.begin("relayimg", true);
  uint32_t size = p.getUInt("size", 0);
  p.end();
  const esp_partition_t* part = lightsImagePart();
  uint8_t b[5] = {'B', (uint8_t)size, (uint8_t)(size >> 8), (uint8_t)(size >> 16), (uint8_t)(size >> 24)};
  if (!oc->writeValue(b, 5, true)) return "link lost";
  std::string r = oc->readValue();
  if (!r.empty()) return r;
  static uint8_t buf[256];
  int chunk = std::min<int>(client->getMTU() - 4, sizeof(buf) - 1);  // 3 octets d'en-tête ATT + 'D'
  progress = 0;
  for (uint32_t off = 0; off < size;) {
    int n = std::min<uint32_t>(chunk, size - off);
    buf[0] = 'D';
    if (esp_partition_read(part, off, buf + 1, n) != ESP_OK) return "flash read";
    // Sans réponse (rapide) ; refusée quand la file d'envoi est pleine : rien n'est parti, on réessaie
    for (uint32_t t0 = millis(); !oc->writeValue(buf, n + 1, false); delay(5))
      if (!client->isConnected() || millis() - t0 > 5000) return "link lost";
    off += n;
    progress = off / (float)size;
  }
  uint8_t e = 'E';
  if (!oc->writeValue(&e, 1, true)) return "link lost";  // avec réponse : toutes les données sont arrivées avant
  r = oc->readValue();
  return r == "ok" ? "" : r.empty() ? "not verified" : r;
}

// Lien chiffré, puis la clé que le relais a donnée à ce M5Dial au premier contact (gardée en NVS). false : le relais
// en a donné une à un autre M5Dial ("Forget the M5Dial" dans sa Web UI pour changer).
static const char* KEY_UUID = "6a3e0006-1f5b-4c4e-9a63-0e1c5d2b7f10";

static bool unlock(NimBLERemoteService* s) {
  NimBLERemoteCharacteristic* kc = s->getCharacteristic(KEY_UUID);
  if (!kc) return true;  // relais d'avant la clé
  if (!client->secureConnection()) return false;
  Preferences p;
  p.begin("relay", false);
  std::string k = p.getString("key", "").c_str();
  if (!k.empty()) kc->writeValue((const uint8_t*)k.data(), k.size(), true);
  std::string r = kc->readValue();  // "ok" : reconnu ; 32 caractères : nouvelle clé (relais neuf ou oublié)
  if (r.size() == 32) p.putString("key", r.c_str());
  p.end();
  return r == "ok" || r.size() == 32;
}

static void connectTask(void*) {
  if (!client) {
    client = NimBLEDevice::createClient();
    client->setConnectTimeout(3000);
  }
  NimBLERemoteCharacteristic* mc = nullptr;
  if (client->connect(addr)) {
    NimBLERemoteService* s = client->getService(SVC_UUID);
    NimBLERemoteCharacteristic* vc = s ? s->getCharacteristic(VER_UUID) : nullptr;
    if (vc) {
      std::string v = vc->readValue();
      std::lock_guard<std::mutex> lock(mtx);
      relayVer = v;
    }
    if (s && !unlock(s)) {
      setStatus("Other M5Dial paired");
      s = nullptr;  // déconnecté plus bas
    }
    if (s && !tried && !lightsImageVersion().empty()) {
      std::string err = sendImage(s);
      progress = -1;
      if (tried) setStatus(err.empty() ? "Relay updated" : "Relay: " + err);
    }
    NimBLERemoteCharacteristic* nc = s ? s->getCharacteristic(NAMES_UUID) : nullptr;
    mc = s ? s->getCharacteristic(MODE_UUID) : nullptr;
    if (nc) {
      setNames(nc->readValue());
      nc->subscribe(true, [](NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) { setNames(std::string((char*)d, n)); });
    }
    if (!mc) bleDisconnect(client);
  }
  modeChr = mc;
  retryAt = millis();
  dirty = true;
  connecting = false;
  vTaskDelete(nullptr);
}

// Connecté seulement sur la page (et OFF_PAGE_MS après l'avoir quittée, pour passer d'une page à l'autre sans
// reconnecter) : le M5Dial n'a que 3 connexions Bluetooth, le téléphone doit toujours garder la sienne.
void lightsService(bool lightsPage) {
  uint32_t now = millis();
  static uint32_t pageAt = 0;
  static bool wasWanted = false;
  if (lightsPage) pageAt = stamp(now);
  bool want = pageAt && now - pageAt < OFF_PAGE_MS;
  wanted = lightsPage;  // la connexion ne part que de la page : hors d'elle, arrêter le scan ne servirait à rien
  if (want && !wasWanted) {  // arrivée sur la page : adresse connue = connexion directe, sinon scan tout de suite
    found = known;
    retryAt = now - 5000;
  }
  wasWanted = want;
  if (modeChr && client && client->isConnected()) {
    if (pendingMode >= 0) {  // scène : un seul essai (mode vide ou refusé : abandonné, lightsSent() le dit)
      int m = pendingMode;
      pendingMode = -1;
      pendingOk = lightsSend(m);
      dirty = true;
    }
    // Page quittée : la place est rendue, tout de suite si la page LED attend sa connexion
    if ((!want || goveeWaiting()) && !connecting) client->disconnect();
    return;
  }
  if (connecting) return;
  if (modeChr) {  // page quittée, ou relais perdu (hors de portée, coupé, ou il a refusé ce M5Dial)
    if (!bleClosed(client)) return;  // fermeture en cours : la barre LED attend aussi (lightsConnected())
    modeChr = nullptr;
    dirty = true;
  }
  if (!want) { found = false; return; }
  // Nouvelle connexion : seulement sur la page, et une fois la barre LED déconnectée (ouvrir une connexion pendant
  // que l'autre se fermait ou s'ouvrait réinitialisait la pile Bluetooth : plantage en passant de Phares à LED).
  if (!lightsPage || goveeBusy() || goveeConnected()) return;
  if (found) {
    found = false;
    connecting = true;
    if (xTaskCreate(connectTask, "lights_conn", 4096, nullptr, 1, nullptr) != pdPASS) connecting = false;
  } else if (!NimBLEDevice::getScan()->isScanning() && millis() - retryAt > 5000) {
    retryAt = millis();
    NimBLEDevice::getScan()->start(4000, false);
  }
}
