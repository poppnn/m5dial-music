// Mise à jour OTA : Bluetooth arrêté (sa mémoire sert au Wi-Fi et au TLS), réseau choisi à la molette parmi les
// réseaux visibles (mot de passe tapé à la molette, ou celui déjà enregistré), version
// en ligne (ota/version.txt), puis firmware de cette plateforme (ota/<plateforme>.bin) écrit dans l'autre
// emplacement d'application ; on démarre dessus au redémarrage. HTTPS vérifié avec les racines de ota_roots.h.
#include <M5Dial.h>
#include <assert.h>
#include <algorithm>
#include <vector>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <NimBLEDevice.h>
#include "ota.h"
#include "ota_roots.h"
#include "app.h"
#include "ble_phone.h"
#include "govee.h"
#include "lights.h"
#include "config.h"
#include "display.h"
#include "encoder.h"
#include "settings.h"
#include "anim.h"
#include "ui.h"
#include "webui.h"

#define OTA_HOST "poppnn.github.io"
#define OTA_BASE "https://" OTA_HOST "/m5dial-music/ota/"
#if defined(TARGET_ANDROID)
#define OTA_FILE "android.bin"
#elif defined(TARGET_WINDOWS)
#define OTA_FILE "windows.bin"
#else
#define OTA_FILE "m5dial.bin"
#endif
#define WIFI_TIMEOUT_MS 30000
#define READ_TIMEOUT_MS 15000
#define NET_WAIT_MS     20000  // le partage de connexion répond au DNS quelques secondes après l'association
#define VERSION_TRIES   3

// État de l'écran, relu par la Web UI (/ota/status) pendant une mise à jour lancée depuis le téléphone.
static std::string stTitle, stLine, stLine2;
static float stProgress = -1;
static void (*idleHook)() = nullptr;  // Web UI : continue de répondre pendant le téléchargement

static void idle(uint32_t ms) {
  for (uint32_t t0 = millis(); millis() - t0 < ms;) {
    if (idleHook) idleHook();
    delay(5);
  }
}

std::string otaStatusJson() {
  char p[16];
  snprintf(p, sizeof(p), "%.3f", stProgress);
  return "{\"title\":" + jsonStr(stTitle) + ",\"line\":" + jsonStr(stLine) + ",\"line2\":" + jsonStr(stLine2) +
         ",\"progress\":" + p + "}";
}

void show(const char* title, const std::string& line, float progress, const std::string& line2) {
  stTitle = title;
  stLine = line;
  stLine2 = line2;
  stProgress = progress;
  uiAlpha = 1;
  uiBackground();
  const int c = 120;
  bool err = !strcmp(title, "Error") || !strncmp(title, "No ", 3);
  if (progress >= 0) {  // téléchargement : grand pourcentage sur l'arc de progression
    uiValueArc(progress, GRAD);
    uiText(uiFit(uiUpper(title), 150, F_CAPTION), c, 80, F_CAPTION, UI_INK3);
    uiText(std::to_string((int)lroundf(progress * 100)) + "%", c, 116, F_DISPLAY, UI_INK);
    uiText(uiFit(line, 170, F_BODY), c, 152, F_BODY, UI_INK2);
    if (!line2.empty()) uiText(uiFit(line2, 150, F_MICRO), c, 172, F_MICRO, UI_INK3);
  } else {
    uiRingStroke(120, 120, 112, 6, UI_SURFACE2);
    uiText(uiFit(uiUpper(title), 160, F_CAPTION), c, 86, F_CAPTION, err ? UI_NEGATIVE : UI_INK3);
    UiFont f = uiWidth(line, F_TITLE) <= 190 ? F_TITLE : F_BODY;  // une adresse longue passe en plus petit
    uiText(uiFit(line, 190, f), c, 114, f, UI_INK);
    if (!line2.empty()) uiText(uiFit(line2, 180, F_BODY), c, 142, F_BODY, UI_INK2);
  }
  frameShift = 0;
  pushFrame();
}

[[noreturn]] static void finish(const char* title, const std::string& line, const std::string& line2 = "",
                                uint32_t ms = 3000) {
  Serial.printf("OTA: %s | %s | %s\n", title, line.c_str(), line2.c_str());
  show(title, line, -1, line2);
  idle(ms);  // la Web UI lit encore le résultat
  ESP.restart();
  for (;;) {}
}

static volatile int wifiReason = 0;  // dernière raison de déconnexion (esp_wifi : 201 réseau absent, 15 / 204 mot de passe...)

// ---------- molette et bouton, lus ici : loop() ne tourne plus pendant la mise à jour ----------
static int readDetents() {
  int d = encoderDetents(settings.encSteps);
  if (d) haptic(d);
  return d;
}

enum Key { K_NONE, K_CLICK, K_LONG };

// Appui court (au relâcher) ou appui long (dès LONG_PRESS_MS, sans clic au relâcher).
static Key readKey() {
  static bool held = false;
  M5Dial.update();
  Key k = K_NONE;
  if (M5Dial.BtnA.isPressed() && !held && M5Dial.BtnA.pressedFor(LONG_PRESS_MS)) { held = true; k = K_LONG; }
  else if (M5Dial.BtnA.wasReleased()) { k = held ? K_NONE : K_CLICK; held = false; }
  if (k != K_NONE) haptic(0);
  return k;
}

// ---------- choix d'un réseau ----------
// Liste à la molette (5 lignes autour de la sélection, comme les Réglages) ; appui = choisir.
static int choose(const char* title, const std::vector<std::string>& items, int sel) {
  Spring scroll;
  scroll.x = sel;
  uint32_t last = millis();
  for (;;) {
    // Crans lus AVANT constrain : c'est une macro qui évalue son premier argument jusqu'à 3 fois (le 2e appel à
    // readDetents() renvoyait 0, la sélection ne bougeait jamais).
    int d = readDetents();
    sel = constrain(sel + d, 0, (int)items.size() - 1);
    if (readKey() == K_CLICK) return sel;
    uint32_t now = millis();
    scroll.step(sel, (now - last) / 1000.f, 280, 26);
    last = now;
    uiAlpha = 1;
    uiBackground();
    uiPicker(title, items.size(), scroll.x, [&](int i) { PickRow r; r.label = items[i]; return r; }, PICK_BROWSE,
             "Press to choose");
    frameShift = 0;
    pushFrame();
    delay(10);
  }
}

// ---------- mot de passe à la molette ----------
// Anneau de saisie : OK, effacer, puis les caractères (minuscules d'abord : les mots de passe de partage de
// connexion en sont souvent faits). Molette = caractère, appui = l'ajouter, appui long = terminé.
static const char PW_CHARS[] = "abcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ -_.!@#$%&*?+=/:;,'\"()[]{}<>^~|\\`";
enum { PW_OK, PW_DEL, PW_FIRST };
static const int PW_COUNT = PW_FIRST + sizeof(PW_CHARS) - 1;

static std::string pwLabel(int e) {
  e = (e % PW_COUNT + PW_COUNT) % PW_COUNT;
  return e == PW_OK ? "OK" : e == PW_DEL ? "DEL" : PW_CHARS[e - PW_FIRST] == ' ' ? "space" : std::string(1, PW_CHARS[e - PW_FIRST]);
}

// Applique l'entrée e de l'anneau au mot de passe. Renvoie 1 = terminé, -1 = retour (effacer sur un mot de passe
// vide), 0 = on continue.
static int pwApply(std::string& pw, int e) {
  if (e == PW_OK) return 1;
  if (e == PW_DEL) {
    if (pw.empty()) return -1;
    pw.pop_back();
  } else if (pw.size() < 63) {
    pw += PW_CHARS[e - PW_FIRST];
  }
  return 0;
}

static bool enterPassword(const std::string& ssid, std::string& pw) {
  int sel = PW_FIRST;
  for (;;) {
    sel = ((sel + readDetents()) % PW_COUNT + PW_COUNT) % PW_COUNT;
    Key k = readKey();
    if (k == K_LONG) return true;
    if (k == K_CLICK) {
      int r = pwApply(pw, sel);
      if (r) return r > 0;
    }
    uiAlpha = 1;
    uiBackground();
    const int c = 120;
    uiText("PASSWORD", c, 38, F_CAPTION, UI_INK3);
    uiText(uiFit(ssid, 140, F_MICRO), c, 54, F_MICRO, UI_INK2);
    uiPill(44, 70, 152, 36, UI_SURFACE1, UI_HAIRLINE);
    std::string shown = pw;  // fin du mot de passe si trop long pour le champ
    while (shown.size() > 1 && uiWidth(shown, F_STRONG) > 128) shown.erase(0, 1);
    int sw = shown.empty() ? 0 : uiWidth(shown, F_STRONG);
    uiText(shown, c - 2, 88, F_STRONG, UI_INK);
    canvas.fillSmoothRoundRect(c - 2 + sw / 2 + 2, 79, 2, 18, 1, uiAccentA());  // curseur
    auto label = [](int e) { std::string l = pwLabel(e); return l == "space" ? std::string("SPACE") : l; };
    for (int d = -2; d <= 2; d++) {  // caractères voisins de part et d'autre, plus petits et plus pâles
      if (!d) continue;
      bool n1 = abs(d) == 1;
      uiText(label(sel + d), c + d * 44, 150 + abs(d) * 4, n1 ? F_BODY : F_SMALL, n1 ? UI_INK3 : UI_INK4);
    }
    bool cmd = sel < PW_FIRST;  // OK ou DEL : disque d'accent
    uiDisc(c, 150, 25, cmd ? GRAD : solid(UI_INK));
    std::string cur = label(sel);
    uiText(cur, c, 150, cur.size() > 1 ? (cur.size() > 3 ? F_CAPTION : F_STRONG) : F_TITLE, UI_ON_ACCENT);
    uiText("PRESS ADD \xC2\xB7 HOLD DONE", c, 200, F_CAPTION, UI_INK3);
    frameShift = 0;
    pushFrame();
    delay(15);
  }
}

// ---------- connexion ----------
// Partage de connexion en 2,4 GHz (iPhone : écran Partage de connexion ouvert, « Maximiser la compatibilité »).
// L'iPhone n'apparaît parfois qu'au bout de quelques secondes : nouvel essai toutes les 8 s. "" = connecté, sinon la
// raison de l'échec.
static std::string connect(const std::string& ssid, const std::string& pass) {
  wifiReason = 0;
  WiFi.begin(ssid.c_str(), pass.c_str());
  for (uint32_t t0 = millis(), tTry = t0; WiFi.status() != WL_CONNECTED;) {
    uint32_t now = millis();
    if (now - t0 > WIFI_TIMEOUT_MS || readKey() == K_CLICK) {
      WiFi.disconnect();
      bool pw = wifiReason == 15 || wifiReason == 202 || wifiReason == 204 || wifiReason == 2;
      return now - t0 <= WIFI_TIMEOUT_MS ? "Cancelled" : pw ? "Wrong password?" : "Not reached (" + std::to_string(wifiReason) + ")";
    }
    if (now - tTry > 8000) {
      tTry = now;
      WiFi.disconnect();
      WiFi.begin(ssid.c_str(), pass.c_str());
    }
    show("Connecting", ssid, -1, std::to_string((now - t0) / 1000) + "s   press = back");
    delay(100);
  }
  return "";
}

// Réseaux visibles (sans doublons, le plus fort d'abord, le réseau enregistré en tête), choix, mot de passe,
// connexion ; recommence jusqu'à ce qu'une connexion réussisse. Le réseau qui marche est enregistré.
static void joinWifi() {
  std::string saved, savedPass;
  bool hasSaved = wifiLoad(saved, savedPass);
  for (;;) {
    show("Wi-Fi", "Scanning...", -1, "Turn the hotspot on");
    int n = WiFi.scanNetworks();
    std::vector<std::string> nets;
    std::vector<bool> open;
    for (int i = 0; i < n; i++) {
      std::string s = WiFi.SSID(i).c_str();
      if (s.empty() || std::find(nets.begin(), nets.end(), s) != nets.end()) continue;
      bool first = hasSaved && s == saved;
      nets.insert(first ? nets.begin() : nets.end(), s);
      open.insert(first ? open.begin() : open.end(), WiFi.encryptionType(i) == WIFI_AUTH_OPEN);
    }
    WiFi.scanDelete();
    std::vector<std::string> items = nets;
    if (hasSaved && !nets.empty() && nets[0] == saved) items[0] += "  (saved)";
    items.push_back("Scan again");
    items.push_back("Cancel");
    int c = choose(nets.empty() ? "No network: hotspot on?" : "Choose the Wi-Fi", items, 0);
    if (c == (int)items.size() - 1) finish("Cancelled", "Restarting...");
    if (c >= (int)nets.size()) continue;
    std::string pass = hasSaved && nets[c] == saved ? savedPass : "";
    if (!open[c] && pass.empty() && !enterPassword(nets[c], pass)) continue;
    std::string err = connect(nets[c], pass);
    if (err.empty()) {
      if (!hasSaved || nets[c] != saved || pass != savedPass) wifiSave(nets[c].c_str(), pass.c_str());
      return;
    }
    // Échec avec le mot de passe enregistré : redemandé. Pas après un retour volontaire (hotspot lent à répondre).
    if (nets[c] == saved && err != "Cancelled") hasSaved = false;
    show("No Wi-Fi", nets[c], -1, err);
    delay(2500);
  }
}

void otaSelfTest() {
  std::string pw;
  assert(pwApply(pw, PW_FIRST) == 0 && pw == "a");                       // premier caractère : 'a'
  assert(pwApply(pw, PW_FIRST + 36) == 0 && pw == "aA");                 // après les 26 minuscules et 10 chiffres
  assert(pwApply(pw, PW_DEL) == 0 && pw == "a" && pwApply(pw, PW_DEL) == 0 && pw.empty());
  assert(pwApply(pw, PW_DEL) == -1 && pwApply(pw, PW_OK) == 1);          // effacer sur vide = retour ; OK = terminé
  assert(pwLabel(-1) == "`" && pwLabel(PW_COUNT) == "OK" && pwLabel(PW_FIRST + 62) == "space");  // l'anneau boucle
}

void wifiSession(const char* title) {
  M5Dial.Display.setBrightness(settingsBacklight());
  show(title, "Stopping Bluetooth...");
  // Les tâches de fond (connexion à la barre LED, découverte du téléphone, commandes en file) finissent d'abord :
  // arrêté sous elles, le Bluetooth libéré les faisait planter. loop() ne tourne plus, rien de nouveau n'arrive.
  // Relais : connexion (3 s) ou envoi de sa mise à jour (~1 min) ; coupé sous la tâche, le Bluetooth la faisait planter
  for (uint32_t t0 = millis(); lightsBusy() && millis() - t0 < 120000;) delay(20);
  for (uint32_t t0 = millis(); (goveeBusy() || bleBusy()) && millis() - t0 < 6000;) delay(20);
  NimBLEDevice::deinit(true);
  displayLowMem();
  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) { wifiReason = info.wifi_sta_disconnected.reason; },
               ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.persistent(false);  // rien d'écrit dans la NVS du Wi-Fi : le réseau est gardé dans nos réglages
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  encoderDetents(settings.encSteps);  // crans tournés avant la session oubliés
  joinWifi();
}

// Mémoire libre (diagnostic des échecs de connexion TLS : ~45 Ko nécessaires, pas de PSRAM).
static std::string ramFree() {
  return std::to_string(heap_caps_get_free_size(MALLOC_CAP_8BIT) / 1024) + " KB free, block " +
         std::to_string(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024) + " KB";
}

// Internet joignable par le partage de connexion : l'association Wi-Fi ne suffit pas, l'iPhone met quelques secondes
// à répondre au DNS. Sans attendre, la première requête échouait ("no connection").
static bool waitInternet() {
  IPAddress ip;
  for (uint32_t t0 = millis(); millis() - t0 < NET_WAIT_MS;) {
    if (WiFi.status() != WL_CONNECTED) return false;
    if (WiFi.hostByName(OTA_HOST, ip) == 1) return true;
    show("Checking", "Waiting for internet...", -1, std::to_string((millis() - t0) / 1000) + " s");
    idle(1000);
  }
  return false;
}

// Échec HTTP en clair : "connection refused" (HTTPClient) recouvre toute connexion qui n'a pas abouti ; la cause
// réelle est l'erreur TLS (mémoire, certificat, réseau), donnée ici avec la mémoire libre.
static std::string httpFail(int code, WiFiClientSecure& client) {
  if (code >= 0) return "HTTP " + std::to_string(code);
  char tls[96] = "";
  int e = client.lastError(tls, sizeof(tls));
  std::string out = HTTPClient::errorToString(code).c_str();
  if (e) {
    char hex[16];
    snprintf(hex, sizeof(hex), "-0x%04X", -e);
    out += std::string(" (TLS ") + hex + ": " + tls + ")";
  }
  return out + ", " + ramFree();
}

// Petit fichier texte de OTA_BASE (version publiée) : une ligne, 40 caractères au plus. "" si lu.
static std::string fetchVersion(const char* file, std::string& ver) {
  std::string err;
  for (int i = 1; i <= VERSION_TRIES; i++) {  // nouvel essai : le premier échoue parfois juste après la connexion
    show("Checking", "Latest version...", -1, i > 1 ? "try " + std::to_string(i) + "/" + std::to_string(VERSION_TRIES) : "");
    WiFiClientSecure client;
    client.setCACert(OTA_ROOTS);
    HTTPClient http;
    http.setTimeout(READ_TIMEOUT_MS);
    http.setReuse(false);  // connexion fermée (et sa mémoire TLS rendue) avant le téléchargement
    if (!http.begin(client, (std::string(OTA_BASE) + file).c_str())) return "Bad address";
    int code = http.GET();
    if (code == HTTP_CODE_OK) {
      String v = http.getString();
      http.end();
      client.stop();
      v.trim();
      if (v.isEmpty() || v.length() > 40) return "Bad version file";
      ver = v.c_str();
      return "";
    }
    err = httpFail(code, client);
    Serial.printf("OTA: version try %d: %s (%s)\n", i, err.c_str(), ramFree().c_str());
    http.end();
    client.stop();
    if (i < VERSION_TRIES) idle(2000);
  }
  return "Version: " + err;
}

std::string otaLatest(std::string& ver) {
  if (!waitInternet()) return "No internet: mobile data on?";
  return fetchVersion("version.txt", ver);
}

// Télécharge OTA_BASE + file et le passe à put(données, n, position). Renvoie la taille reçue ; en cas d'échec,
// fail() annule l'écriture en cours puis finish() redémarre.
static int fetch(const char* file, const std::string& ver, size_t max, bool (*put)(const uint8_t*, int, int),
                 void (*fail)()) {
  WiFiClientSecure client;
  client.setCACert(OTA_ROOTS);
  HTTPClient http;
  http.setTimeout(READ_TIMEOUT_MS);
  http.setReuse(false);
  show("Downloading", ver, 0);
  if (!http.begin(client, (std::string(OTA_BASE) + file).c_str())) { fail(); finish("Error", "Bad address"); }
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    fail();
    std::string why = httpFail(code, client);
    finish("Error", "Firmware: " + why.substr(0, why.find(", ")), why.substr(why.find(", ") + 2), 8000);
  }
  int len = http.getSize();  // -1 : le serveur n'a pas donné la taille, on lit jusqu'à la fin de la connexion
  if (len > (int)max) { fail(); finish("Error", "Firmware too big", std::to_string(len / 1024) + " KB"); }
  WiFiClient* s = http.getStreamPtr();
  static uint8_t buf[4096];
  int got = 0;
  uint32_t last = millis(), shown = 0;
  while (len < 0 || got < len) {
    if (idleHook) idleHook();
    size_t avail = s->available();
    if (!avail) {
      if (len < 0 && !s->connected()) break;  // taille inconnue : fin du fichier = connexion fermée
      if (millis() - last > READ_TIMEOUT_MS) { fail(); finish("Error", "Download cut"); }
      delay(2);
      continue;
    }
    int n = s->readBytes(buf, min<size_t>(avail, sizeof(buf)));
    if (n <= 0 || got + n > (int)max || !put(buf, n, got)) {
      fail();
      finish("Error", "Flash write");
    }
    got += n;
    last = millis();
    if (last - shown > 150) {
      show("Downloading", ver, len > 0 ? got / (float)len : -1, len > 0 ? "" : std::to_string(got / 1024) + " KB");
      shown = last;
    }
  }
  http.end();
  return got;
}

// Firmware du relais phares (ota/relay.bin) gardé dans "bootanim", inutilisée : la page Phares l'envoie ensuite au
// relais en Bluetooth (lights.cpp). Effacé par secteur de 4 Ko au fil de l'écriture.
static const esp_partition_t* relayPart;
static uint32_t relayErased;
static bool installed = false;  // firmware du M5Dial déjà écrit et vérifié : le relais peut échouer

static bool relayPut(const uint8_t* b, int n, int off) {
  uint32_t end = off + n;
  if (end > relayErased) {
    uint32_t to = (end + 4095) & ~4095u;
    if (esp_partition_erase_range(relayPart, relayErased, to - relayErased) != ESP_OK) return false;
    relayErased = to;
  }
  return esp_partition_write(relayPart, off, b, n) == ESP_OK;
}

// Sa version (ota/relay.txt) ne change qu'avec son code : pas de téléchargement, ni d'envoi au relais, à chaque mise à
// jour du M5Dial ; et il peut être le seul à avoir changé.
static std::string relayVer;
bool otaRelayNew() {
  relayPart = lightsImagePart();
  return relayPart && fetchVersion("relay.txt", relayVer).empty() && relayVer != lightsImageVersion();
}

// true si une nouvelle image du relais vient d'être téléchargée.
static bool relayDownload() {
  if (!otaRelayNew()) return false;
  lightsImageSave(0, "");  // invalide tant qu'elle n'est pas complète
  relayErased = 0;
  int got = fetch("relay.bin", "Relay " + relayVer, relayPart->size, relayPut,
                  [] { if (installed) finish("Updated", "Restarting", "Relay file: next time"); });
  if (got) lightsImageSave(got, relayVer);
  return got > 0;
}

void otaInstall(const std::string& version, void (*hook)()) {
  idleHook = hook;
  std::string ver = "v" + version;
  if (version == FW_VERSION) {
    if (relayDownload()) finish("Up to date", ver, "Relay: open Headlights");
    finish("Up to date", ver);
  }
  // Emplacement et tampon d'écriture (4 Ko) réservés AVANT la connexion TLS du téléchargement : pendant qu'elle est
  // ouverte (~45 Ko), sans PSRAM, ces 4 Ko pouvaient manquer ("No room for the firmware"). Taille exacte inconnue
  // ici : l'emplacement entier, ramené à ce qui a été reçu par Update.end(true).
  const esp_partition_t* slot = esp_ota_get_next_update_partition(nullptr);
  if (!slot) finish("Error", "No update slot", "Install once over USB (web flasher)", 5000);
  if (!Update.begin(UPDATE_SIZE_UNKNOWN))
    finish("Error", std::string("Update: ") + Update.errorString(),
           std::to_string(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024) + " KB free", 5000);
  int got = fetch(OTA_FILE, ver, slot->size,
                  [](const uint8_t* b, int n, int) { return Update.write((uint8_t*)b, n) == (size_t)n; },
                  [] { Update.abort(); });
  // Vérifie l'image (en-tête, empreinte SHA-256) avant de la rendre démarrable : une image abîmée n'est jamais lancée
  if (!got || !Update.end(true)) { Update.abort(); finish("Error", got ? Update.errorString() : "Empty download"); }
  installed = true;
  relayDownload();  // en dernier : coupé, il ne fait pas perdre la mise à jour du M5Dial (repris à la prochaine vérification)
  finish("Updated", ver + ", restarting");
}

void otaRun() {
  wifiSession("Update");
  std::string ver, err = otaLatest(ver);
  if (!err.empty()) finish("Error", err, ramFree(), 6000);
  otaInstall(ver);
}
