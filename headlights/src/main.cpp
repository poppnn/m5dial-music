// Relais phares (ESP32-C3 SuperMini + CC1101). Le M5Dial (page Phares, tous les firmwares) s'y connecte en Bluetooth et
// écrit le mode choisi (0..7) ; le C3 émet le fichier .sub du Flipper Zero de ce mode, comme la télécommande d'origine.
// Bouton BOOT : Wi-Fi "M5Dial Phares" (http://192.168.4.1) pour envoyer jusqu'à 8 fichiers, les nommer et les essayer ;
// encore un appui (ou 10 min après le départ du téléphone) : Wi-Fi coupé. LED bleue : allumée pendant le Wi-Fi, éteinte à l'émission.
// Seul le premier M5Dial est accepté ensuite : lien chiffré, puis clé secrète que le relais lui a donnée une fois
// (une adresse Bluetooth se copie, la clé non). "Forget the M5Dial" dans la Web UI : le prochain M5Dial la reçoit.
#include <Arduino.h>
#include <DNSServer.h>
#include <ELECHOUSE_CC1101_SRC_DRV.h>
#include <LittleFS.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include "sub.h"
#include "page.h"

// Câblage CC1101 -> SuperMini (VCC sur 3V3, surtout pas 5 V)
#define PIN_SCK  4
#define PIN_MISO 5
#define PIN_MOSI 6
#define PIN_CSN  7
#define PIN_GDO0 3   // données à émettre (mode asynchrone)
#define PIN_LED  8   // LED bleue de la carte, allumée à l'état bas
#define PIN_BOOT 9   // bouton BOOT, appuyé = bas

#define SLOTS 8  // le M5Dial n'affiche que les emplacements qui ont un fichier
#define AP_SSID "M5Dial Phares"
#define AP_PASS "phares2026"   // Wi-Fi ouvert seulement après un appui sur BOOT (accès à la voiture)
#define AP_IDLE_MS 600000  // Wi-Fi coupé 10 min après le départ du téléphone

// Mêmes UUID dans le firmware du M5Dial (src/lights.cpp)
#define SVC_UUID   "6a3e0001-1f5b-4c4e-9a63-0e1c5d2b7f10"
#define MODE_UUID  "6a3e0002-1f5b-4c4e-9a63-0e1c5d2b7f10"  // écriture : 1 octet, mode 0..SLOTS-1
#define VER_UUID   "6a3e0004-1f5b-4c4e-9a63-0e1c5d2b7f10"  // lecture : version du firmware
// Mise à jour par le M5Dial : 'B' + taille (4 octets, petit-boutiste), puis 'D' + données (écritures sans réponse,
// dans l'ordre), puis 'E'. Lecture : "" en cours, "ok" (le relais redémarre), sinon l'erreur.
#define OTA_UUID   "6a3e0005-1f5b-4c4e-9a63-0e1c5d2b7f10"
#define NAMES_UUID "6a3e0003-1f5b-4c4e-9a63-0e1c5d2b7f10"  // lecture / notification : un nom par emplacement, séparés par "\n" ("" = vide)
// Clé (lien chiffré) : lecture = la clé si aucun M5Dial n'en a encore reçu (elle lui est donnée), "ok" si ce lien
// est reconnu, "" sinon ; écriture = la clé, pour être reconnu. Mode et mise à jour : liens reconnus seulement.
#define KEY_UUID   "6a3e0006-1f5b-4c4e-9a63-0e1c5d2b7f10"

#ifndef FW_VERSION
#define FW_VERSION "dev"  // le CI injecte "r<nombre de commits de headlights/>"
#endif

static Preferences prefs;
static WebServer web(80);
static DNSServer dns;
static NimBLECharacteristic* namesChr = nullptr;
static volatile int pending = -1;  // mode reçu du M5Dial, émis dans loop() (pas dans la tâche Bluetooth)
static bool apOn = false;
static uint32_t lastReq = 0;  // dernier instant avec un téléphone connecté au Wi-Fi
static bool radioOk = false;
static volatile uint32_t rebootAt = 0;  // mise à jour installée : redémarrage dans loop()
static String peer, key;                 // M5Dial accepté et sa clé (Preferences "peer", "key")
static volatile uint16_t trusted = BLE_HS_CONN_HANDLE_NONE;  // lien qui a donné la bonne clé
static volatile bool bleOta = false;  // la mise à jour en cours vient du M5Dial (sinon : de la Web UI, à ne pas couper)

static bool isTrusted(NimBLEConnInfo& i) { return i.isEncrypted() && i.getConnHandle() == trusted; }

static String path(int i) { return "/" + String(i) + ".sub"; }
static String slotName(int i) { return prefs.getString(("n" + String(i)).c_str(), "Mode " + String(i + 1)); }

// Lit et vérifie un fichier .sub. "" si bon.
static std::string load(const String& file, Sub& s) {
  File f = LittleFS.open(file);
  if (!f) return "empty";
  size_t n = f.size();
  String txt = f.readString();
  if (txt.length() != n) return "not enough memory";  // String s'arrête sans erreur (64 Ko, ou mémoire pleine)
  try {
    return subParse(txt.c_str(), s);
  } catch (const std::bad_alloc&) {
    s = Sub();
    return "not enough memory";
  }
}

// Seulement les modes que le relais peut vraiment émettre (radio présente, fichier lisible) : pour les autres, le M5Dial
// afficherait "Sent" pour rien.
static void publishNames() {
  String s;
  Sub sub;
  for (int i = 0; i < SLOTS; i++) s += (i ? "\n" : "") + (radioOk && load(path(i), sub).empty() ? slotName(i) : String());
  if (namesChr) { namesChr->setValue(s.c_str()); namesChr->notify(); }
}

// Émet les durées sur GDO0. Longs silences (> 3 ms) : la tâche rend la main (Bluetooth, chien de garde) puis
// reprend à l'heure ; le reste est attendu en boucle, sur l'horloge µs (pas de dérive cumulée).
static bool transmit(int i) {
  Sub s;
  if (!radioOk || !load(path(i), s).empty()) return false;
  digitalWrite(PIN_LED, HIGH);
  ELECHOUSE_cc1101.setModulation(s.fsk ? 0 : 2);  // 0 = 2-FSK, 2 = ASK / OOK
  if (s.fsk) ELECHOUSE_cc1101.setDeviation(s.devKhz);
  ELECHOUSE_cc1101.setMHZ(s.freq / 1e6f);
  ELECHOUSE_cc1101.SetTx();
  uint32_t next = micros();
  for (int32_t d : s.t) {
    digitalWrite(PIN_GDO0, d > 0);
    next += abs(d);
    if (d < -3000) delay((-d - 2000) / 1000);
    while ((int32_t)(micros() - next) < 0) {}
  }
  digitalWrite(PIN_GDO0, LOW);
  ELECHOUSE_cc1101.setSidle();
  digitalWrite(PIN_LED, apOn ? LOW : HIGH);
  return true;
}

class ServerCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* srv, NimBLEConnInfo& info) override {
    // Autre adresse que le M5Dial mémorisé : refusé tout de suite (la clé reste la vraie protection)
    if (!peer.isEmpty() && peer != info.getAddress().toString().c_str()) srv->disconnect(info.getConnHandle());
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo& info, int) override {
    if (info.getConnHandle() != trusted) return;
    trusted = BLE_HS_CONN_HANDLE_NONE;
    if (bleOta) Update.abort();  // envoi coupé : l'ancien firmware reste
    bleOta = false;
  }
};

class KeyCB : public NimBLECharacteristicCallbacks {
  void onRead(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
    if (!info.isEncrypted()) return c->setValue("");
    if (key.isEmpty()) {  // premier M5Dial : il reçoit la clé, et son adresse est gardée
      char k[33];
      for (int i = 0; i < 4; i++) snprintf(k + i * 8, 9, "%08lx", (unsigned long)esp_random());
      key = k;
      peer = info.getAddress().toString().c_str();
      prefs.putString("key", key);
      prefs.putString("peer", peer);
      trusted = info.getConnHandle();
      return c->setValue(key.c_str());
    }
    c->setValue(isTrusted(info) ? "ok" : "");
  }
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
    if (info.isEncrypted() && !key.isEmpty() && c->getValue() == key.c_str()) trusted = info.getConnHandle();
    c->setValue("");
  }
};

class OtaCB : public NimBLECharacteristicCallbacks {
  std::string err;
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
    std::string v = c->getValue();
    if (v.empty() || !isTrusted(info)) return;
    const uint8_t* d = (const uint8_t*)v.data();
    if (v[0] == 'B' && v.size() == 5) {
      if (bleOta) Update.abort();
      uint32_t size = d[1] | d[2] << 8 | d[3] << 16 | (uint32_t)d[4] << 24;
      err = Update.isRunning() ? "busy" : Update.begin(size) ? "" : Update.errorString();
      bleOta = err.empty();
    } else if (v[0] == 'D') {
      if (bleOta && Update.write((uint8_t*)d + 1, v.size() - 1) != v.size() - 1) err = Update.errorString();
    } else if (v[0] == 'E') {
      if (bleOta && !Update.end()) err = Update.errorString();  // image vérifiée (taille annoncée, SHA-256)
      if (bleOta && err.empty()) { rebootAt = millis() + 1000; bleOta = false; }  // le M5Dial lit "ok" avant
    }
    c->setValue(rebootAt ? "ok" : err.c_str());
    if (!err.empty() && bleOta) { Update.abort(); bleOta = false; }
  }
};

class ModeCB : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
    std::string v = c->getValue();
    if (isTrusted(info) && v.size() == 1 && (uint8_t)v[0] < SLOTS) pending = (uint8_t)v[0];
  }
};

static void startBle() {
  NimBLEDevice::init(AP_SSID);
  NimBLEDevice::setSecurityAuth(false, false, true);  // chiffré (Secure Connections) à chaque connexion, rien d'enregistré
  NimBLEServer* srv = NimBLEDevice::createServer();
  srv->setCallbacks(new ServerCB());
  srv->advertiseOnDisconnect(true);  // NimBLE 2.x : désactivé par défaut, le relais restait invisible après la 1re déconnexion
  NimBLEService* svc = srv->createService(SVC_UUID);
  svc->createCharacteristic(MODE_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC)->setCallbacks(new ModeCB());
  svc->createCharacteristic(KEY_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::WRITE |
                                          NIMBLE_PROPERTY::WRITE_ENC)
      ->setCallbacks(new KeyCB());
  namesChr = svc->createCharacteristic(NAMES_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  svc->createCharacteristic(VER_UUID, NIMBLE_PROPERTY::READ)->setValue(FW_VERSION);
  svc->createCharacteristic(OTA_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::WRITE |
                                          NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC)
      ->setCallbacks(new OtaCB());
  svc->start();
  publishNames();
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(SVC_UUID);
  adv->setName(AP_SSID);
  adv->start();
}

// ---------- Web UI ----------
static int slotArg() {
  int i = web.arg("i").toInt();
  return web.hasArg("i") && i >= 0 && i < SLOTS ? i : -1;
}

static String jsonStr(const String& s) {
  String o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\';
    if ((uint8_t)c >= 0x20) o += c;
  }
  return o + "\"";
}

static void sendState() {
  String o = "{\"ver\":\"" FW_VERSION "\",\"radio\":" + String(radioOk ? "true" : "false") + ",\"peer\":" + jsonStr(peer) +
             ",\"slots\":[";
  for (int i = 0; i < SLOTS; i++) {
    Sub s;
    std::string err = load(path(i), s);
    String info = err.empty() ? String(s.freq / 1e6, 2) + " MHz, " + (s.fsk ? "FSK" : "AM") + ", " + s.protocol.c_str() +
                                ", " + String(s.t.size()) + " pulses"
                              : String(err.c_str());
    o += (i ? "," : "") + String("{\"name\":") + jsonStr(slotName(i)) + ",\"ok\":" + (err.empty() ? "true" : "false") +
         ",\"info\":" + jsonStr(info) + "}";
  }
  web.send(200, "application/json", o + "]}");
}

static File upFile;
static String upErr, upName;

static void onUpload() {  // reçu dans /tmp.sub, gardé seulement s'il se lit
  HTTPUpload& u = web.upload();
  if (u.status == UPLOAD_FILE_START) {
    upErr = slotArg() < 0 ? "slot" : "";
    upName = u.filename;
    upFile = LittleFS.open("/tmp.sub", "w");
    if (!upFile) upErr = "storage";
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (upFile && u.totalSize + u.currentSize > SUB_MAX_BYTES) upErr = "file too big: record about 2 seconds";
    else if (upFile && upErr.isEmpty() && upFile.write(u.buf, u.currentSize) != u.currentSize) upErr = "storage full";
  } else if (u.status == UPLOAD_FILE_END || u.status == UPLOAD_FILE_ABORTED) {
    if (upFile) upFile.close();
    if (u.status == UPLOAD_FILE_ABORTED) upErr = "aborted";
  }
}

static void uploadDone() {
  int i = slotArg();
  if (upErr.isEmpty()) {
    Sub s;
    upErr = load("/tmp.sub", s).c_str();
  }
  if (!upErr.isEmpty()) {
    LittleFS.remove("/tmp.sub");
    web.send(400, "application/json", "{\"error\":" + jsonStr(upErr) + "}");
    return;
  }
  LittleFS.remove(path(i));
  LittleFS.rename("/tmp.sub", path(i));
  // Le mode prend le nom du fichier ("Yellow.sub" : "Yellow"), modifiable ensuite
  int dot = upName.lastIndexOf('.');
  if (dot > 0) upName.remove(dot);
  upName.trim();
  if (!upName.isEmpty()) prefs.putString(("n" + String(i)).c_str(), upName.substring(0, 20));
  publishNames();
  web.send(200, "application/json", "{}");
}

// Mise à jour depuis la Web UI : relay-firmware.bin du web flasher, écrit dans l'autre emplacement
static void onFwUpload() {
  HTTPUpload& u = web.upload();
  if (u.status == UPLOAD_FILE_START) {
    upErr = bleOta ? "the M5Dial is updating the relay" : Update.begin(UPDATE_SIZE_UNKNOWN) ? "" : Update.errorString();
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (upErr.isEmpty() && Update.write(u.buf, u.currentSize) != u.currentSize) upErr = Update.errorString();
  } else if (u.status == UPLOAD_FILE_END) {
    if (upErr.isEmpty() && !Update.end(true)) upErr = Update.errorString();
  } else if (u.status == UPLOAD_FILE_ABORTED) {
    upErr = "aborted";
  }
  if (!upErr.isEmpty() && !bleOta && Update.isRunning()) Update.abort();
}

// Déclarées une fois : web.stop() ne les retire pas (redéclarées à chaque appui sur BOOT, elles s'accumulaient)
static void webRoutes() {
  web.on("/", HTTP_GET, [] { web.send_P(200, "text/html", PAGE_HTML); });
  web.on("/state", HTTP_GET, sendState);
  web.on("/upload", HTTP_POST, uploadDone, onUpload);
  web.on("/name", HTTP_POST, [] {
    int i = slotArg();
    String n = web.arg("n");
    n.trim();
    if (i < 0 || n.isEmpty() || n.length() > 20) return web.send(400, "application/json", "{\"error\":\"name: 1 to 20 characters\"}");
    prefs.putString(("n" + String(i)).c_str(), n);
    publishNames();
    web.send(200, "application/json", "{}");
  });
  web.on("/test", HTTP_POST, [] {
    int i = slotArg();
    bool ok = i >= 0 && transmit(i);
    web.send(ok ? 200 : 400, "application/json", ok ? "{}" : "{\"error\":\"nothing sent (empty slot or no CC1101)\"}");
  });
  web.on("/clear", HTTP_POST, [] {
    int i = slotArg();
    if (i >= 0) LittleFS.remove(path(i));
    publishNames();
    web.send(200, "application/json", "{}");
  });
  web.on("/update", HTTP_POST, [] {
    if (!upErr.isEmpty()) return web.send(400, "application/json", "{\"error\":" + jsonStr(upErr) + "}");
    web.send(200, "application/json", "{}");
    rebootAt = millis() + 1000;  // la réponse part d'abord
  }, onFwUpload);
  web.on("/forget", HTTP_POST, [] {
    prefs.remove("peer");
    prefs.remove("key");
    peer = key = "";
    web.send(200, "application/json", "{}");
  });
  // Portail captif : tout nom répond 192.168.4.1 et toute autre adresse renvoie à la page, que le téléphone ouvre seul
  web.onNotFound([] { web.sendHeader("Location", "http://192.168.4.1/"); web.send(302, "text/plain", ""); });
}

static void startAp() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  dns.start(53, "*", WiFi.softAPIP());
  web.begin();
  apOn = true;
  lastReq = millis();
  digitalWrite(PIN_LED, LOW);
}

static void stopAp() {
  web.stop();
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  apOn = false;
  digitalWrite(PIN_LED, HIGH);
}

void setup() {
  Serial.begin(115200);
  subSelfTest();
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  pinMode(PIN_BOOT, INPUT_PULLUP);
  prefs.begin("phares", false);
  peer = prefs.getString("peer", "");
  key = prefs.getString("key", "");
  webRoutes();
  LittleFS.begin(true);  // formaté au premier démarrage
  ELECHOUSE_cc1101.setSpiPin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_CSN);
  ELECHOUSE_cc1101.Init();
  radioOk = ELECHOUSE_cc1101.getCC1101();
  if (radioOk) {
    ELECHOUSE_cc1101.setCCMode(0);  // asynchrone : l'émetteur suit la broche GDO0
    ELECHOUSE_cc1101.setPA(10);     // dBm
    ELECHOUSE_cc1101.setSidle();
  }
  pinMode(PIN_GDO0, OUTPUT);
  digitalWrite(PIN_GDO0, LOW);
  Serial.printf("CC1101 %s\n", radioOk ? "OK" : "NOT FOUND (check the wiring)");
  startBle();
}

void loop() {
  static bool wasDown = false;
  static uint32_t pressAt = 0;
  bool down = digitalRead(PIN_BOOT) == LOW;
  if (down && !wasDown && millis() - pressAt > 400) {  // 400 ms : les rebonds du bouton ne comptent pas
    pressAt = millis();
    apOn ? stopAp() : startAp();
  }
  wasDown = down;
  if (apOn) {
    dns.processNextRequest();
    web.handleClient();
    if (WiFi.softAPgetStationNum()) lastReq = millis();  // coupé 10 min après le départ du téléphone
    if (millis() - lastReq > AP_IDLE_MS) stopAp();
  }
  if (rebootAt && (int32_t)(millis() - rebootAt) > 0) ESP.restart();
  int m = pending;
  if (m >= 0) {
    pending = -1;
    transmit(m);
  }
  delay(apOn ? 2 : 20);
}
