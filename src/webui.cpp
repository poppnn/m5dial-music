// Web UI servie par le M5Dial sur le partage de connexion (voir webui.h). Serveur HTTP simple (port 80, sans mot de
// passe : seuls les appareils déjà sur TON partage de connexion la voient, et seule sa propre page peut la commander),
// une requête à la fois.
#include <M5Dial.h>
#include <WebServer.h>
#include <WiFi.h>
#include <NimBLEDevice.h>
#include <assert.h>
#include <algorithm>
#include <vector>
#include "webui.h"
#include "webui_page.h"
#include "config.h"
#include "gb.h"
#include "govee.h"
#include "lights.h"
#include "ota.h"
#include "settings.h"

#define IDLE_MS (15 * 60 * 1000UL)  // sans requête : fin de session

struct Dev { std::string id, name; };  // id = "adresse/type" (type d'adresse NimBLE)
static std::vector<Dev> devs;           // relevés avant l'arrêt du Bluetooth

std::string jsonStr(const std::string& s) {
  std::string o = "\"";
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
    else if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
    else o += (char)c;
  }
  return o + "\"";
}

template <typename T, size_t N>
static std::string list(const T (&a)[N]) {  // [0,10,20]
  std::string o = "[";
  for (size_t i = 0; i < N; i++) o += (i ? "," : "") + std::to_string(a[i]);
  return o + "]";
}

std::string configJson() {
  const Settings& s = settings;
  char b[512];
  snprintf(b, sizeof(b),
           "{\"firmware\":\"%s %s\",\"encSteps\":%u,\"dimAfterS\":%u,\"sleepAfterMin\":%u,\"briDay\":%u,"
           "\"briNight\":%u,\"briMode\":%u,\"nightFrom\":%u,\"nightTo\":%u,\"notifMode\":%u,\"accent\":%u,\"haptic\":%u,"
           "\"ledColor\":%d,\"ledHue\":%d,\"ledCustom\":%d,\"ledBri\":%d,",
           FW_VERSION, FW_VARIANT, s.encSteps, s.dimAfterS, s.sleepAfterMin, s.briDay, s.briNight, s.briMode,
           s.nightFrom, s.nightTo, s.notifMode, s.accent, s.haptic, ledColor, ledHue, ledCustom ? 1 : 0, ledBri);
  std::string o = b, ssid, pass;
  o += "\"pageOrder\":" + jsonStr(pageOrderText(s.pageOrder)) + ",\"pages\":[";
  for (int i = 0; i < PAGE_COUNT; i++) o += (i ? "," : "") + jsonStr(PAGE_NAMES[i]);
  o += "],\"wifiSsid\":" + jsonStr(wifiLoad(ssid, pass) ? ssid : "") + ",\"accents\":[";
  for (int i = 0; i < ACCENT_COUNT; i++) o += (i ? "," : "") + jsonStr(ACCENT_NAMES[i]);
  o += "]";
  for (int i = 0; i < SCENE_COUNT; i++) o += ",\"sc" + std::to_string(i) + "\":" + jsonStr(sceneText(scenes[i]));
  o += ",\"relayModes\":[";  // noms gardés depuis la dernière connexion au relais ("" = emplacement vide)
  for (int i = 0; i < LIGHT_MODES; i++) o += (i ? "," : "") + jsonStr(lightsName(i));
  o += "],\"ledColors\":[";
  for (int i = 0; i < LED_COLOR_COUNT; i++) o += (i ? "," : "") + jsonStr(LED_COLORS[i].name);
  o += "],\"opts\":{\"dimAfterS\":" + list(DIM_OPTS) + ",\"sleepAfterMin\":" + list(SLEEP_OPTS) +
       ",\"briDay\":" + list(BRI_DAY_OPTS) + ",\"briNight\":" + list(BRI_NIGHT_OPTS) + "},\"devices\":[";
  for (size_t i = 0; i < devs.size(); i++)
    o += std::string(i ? "," : "") + "{\"id\":" + jsonStr(devs[i].id) + ",\"name\":" + jsonStr(devs[i].name) + "}";
  return o + "]}";
}

// Champ numérique entier : absent = on garde la valeur ; présent mais pas un nombre dans [lo, hi] = refusé.
static bool num(const std::string& js, const char* key, long lo, long hi, long& v, std::string& err) {
  std::string t;
  if (!gbField(js, key, t)) return false;
  char* end;
  long x = strtol(t.c_str(), &end, 10);
  if (t.empty() || *end || x < lo || x > hi) { if (err.empty()) err = key; return false; }
  v = x;
  return true;
}

// Champ à choix : en plus, l'une des valeurs de la liste (sinon la page Réglages en afficherait une autre).
template <typename T, size_t N>
static bool pick(const std::string& js, const char* key, const T (&opts)[N], long& v, std::string& err) {
  if (!num(js, key, 0, 65535, v, err)) return false;
  if (std::find(opts, opts + N, v) != opts + N) return true;
  if (err.empty()) err = key;
  return false;
}

// Tout est vérifié avant d'appliquer quoi que ce soit : un fichier à moitié faux ne change rien.
std::string configApply(const std::string& js) {
  Settings s = settings;
  long v, color = ledColor, hue = ledHue, custom = ledCustom, bri = ledBri;
  std::string err;
  if (num(js, "encSteps", 1, 4, v, err)) s.encSteps = v;
  if (pick(js, "dimAfterS", DIM_OPTS, v, err)) s.dimAfterS = v;
  if (pick(js, "sleepAfterMin", SLEEP_OPTS, v, err)) s.sleepAfterMin = v;
  if (pick(js, "briDay", BRI_DAY_OPTS, v, err)) s.briDay = v;
  if (pick(js, "briNight", BRI_NIGHT_OPTS, v, err)) s.briNight = v;
  if (num(js, "briMode", 0, 2, v, err)) s.briMode = v;
  if (num(js, "nightFrom", 0, 23, v, err)) s.nightFrom = v;
  if (num(js, "nightTo", 0, 23, v, err)) s.nightTo = v;
  if (num(js, "notifMode", 0, NOTIF_FULL, v, err)) s.notifMode = v;
  if (num(js, "accent", 0, ACCENT_COUNT - 1, v, err)) s.accent = v;
  if (num(js, "haptic", 0, 1, v, err)) s.haptic = v;
  std::string t;
  if (gbField(js, "pageOrder", t) && !pageOrderParse(t, s.pageOrder) && err.empty()) err = "pageOrder";
  num(js, "ledColor", 0, LED_COLOR_COUNT - 1, color, err);
  num(js, "ledHue", 0, 359, hue, err);
  num(js, "ledCustom", 0, 1, custom, err);
  num(js, "ledBri", 5, 100, bri, err);
  Scene sc[SCENE_COUNT];
  memcpy(sc, scenes, sizeof(sc));
  for (int i = 0; i < SCENE_COUNT; i++) {
    std::string key = "sc" + std::to_string(i);
    if (gbField(js, key.c_str(), t) && !sceneParse(t, sc[i]) && err.empty()) err = key;
  }
  std::string ssid, pass, oldSsid, oldPass;
  bool hasOld = wifiLoad(oldSsid, oldPass), setWifi = gbField(js, "wifiSsid", ssid) && !ssid.empty();
  if (setWifi) {  // mot de passe absent ("unchanged" dans la page) : celui déjà enregistré, même si le nom change
    pass = gbField(js, "wifiPass", t) ? t : oldPass;
    if (ssid.size() > 32 || pass.size() > 63) err = err.empty() ? "wifi" : err;
  }
  if (!err.empty()) return err;
  settings = s;
  settingsSave();
  if (memcmp(sc, scenes, sizeof(sc))) {
    memcpy(scenes, sc, sizeof(sc));
    scenesSave();
  }
  ledColor = color;
  ledHue = hue;
  ledCustom = custom;
  ledBri = bri;
  ledStateSave({(uint8_t)ledColor, (uint16_t)ledHue, ledCustom, (uint8_t)ledBri});
  if (setWifi && (!hasOld || ssid != oldSsid || pass != oldPass)) wifiSave(ssid.c_str(), pass.c_str());
  return "";
}

static WebServer* server = nullptr;
static uint32_t lastReq = 0;
static std::string otaVer;        // version publiée, lue par /ota/check
static bool otaRelay = false;     // seul le firmware du relais phares est nouveau
static bool otaWanted = false, otaBusy = false;

static void sendJson(int code, const std::string& body) {
  lastReq = millis();
  server->send(code, "application/json", body.c_str());
}

// Un autre site ouvert dans le navigateur du téléphone peut lui aussi joindre cette adresse. Host : bien notre adresse
// (pas un nom de domaine qui pointe ici) ; Origin, envoyé avec chaque POST : bien notre page.
static bool fromOurPage() {
  String ip = WiFi.localIP().toString(), origin = server->header("Origin");
  return server->hostHeader() == ip && (origin.isEmpty() || origin == "http://" + ip);
}

void webuiRun() {
  devs.clear();
  for (int i = 0; i < NimBLEDevice::getNumBonds(); i++) {
    NimBLEAddress a = NimBLEDevice::getBondedAddress(i);
    devs.push_back({a.toString() + "/" + std::to_string(a.getType()), bondName(a.toString())});
  }
  wifiSession("Web UI");
  WebServer web(80);
  server = &web;
  static const char* headers[] = {"Origin"};
  web.collectHeaders(headers, 1);
  auto on = [&](const char* path, HTTPMethod method, void (*handler)()) {
    web.on(path, method, [handler] {
      if (fromOurPage()) handler();
      else server->send(403, "application/json", "{\"error\":\"other site\"}");
    });
  };
  on("/", HTTP_GET, [] { lastReq = millis(); server->send_P(200, "text/html", WEBUI_PAGE); });
  on("/config", HTTP_GET, [] { sendJson(200, configJson()); });
  on("/config", HTTP_POST, [] {
    std::string err = configApply(server->arg("plain").c_str());
    sendJson(err.empty() ? 200 : 400, err.empty() ? configJson() : "{\"error\":" + jsonStr(err) + "}");
  });
  on("/forget", HTTP_POST, [] {
    std::string id = server->arg("id").c_str();
    for (size_t i = 0; i < devs.size(); i++)
      if (devs[i].id == id) { bondForgetLater(id); devs.erase(devs.begin() + i); return sendJson(200, configJson()); }
    sendJson(404, "{\"error\":\"device\"}");
  });
  // Mise à jour : vérifier (version publiée), puis installer ; l'écran du M5Dial est relayé par /ota/status.
  on("/ota/check", HTTP_POST, [] {
    // Pendant une installation (page rechargée) : 2e connexion TLS à côté du téléchargement (pas de PSRAM), et ce
    // serveur rappelé depuis l'un de ses propres gestionnaires par l'attente entre deux essais.
    if (otaBusy) return sendJson(409, "{\"error\":\"updating\"}");
    std::string err = otaLatest(otaVer);
    if (!err.empty()) { otaVer.clear(); return sendJson(502, "{\"error\":" + jsonStr(err) + "}"); }
    otaRelay = otaVer == FW_VERSION && otaRelayNew();
    sendJson(200, "{\"current\":" + jsonStr(FW_VERSION) + ",\"latest\":" + jsonStr(otaVer) + ",\"relay\":" +
                      (otaRelay ? "true}" : "false}"));
  });
  on("/ota/install", HTTP_POST, [] {
    if (otaVer.empty() || (otaVer == FW_VERSION && !otaRelay)) return sendJson(409, "{\"error\":\"check first\"}");
    otaWanted = true;  // lancée par la boucle, une fois cette réponse envoyée
    sendJson(200, "{}");
  });
  on("/ota/status", HTTP_GET, [] { sendJson(200, otaStatusJson()); });
  on("/exit", HTTP_POST, [] {
    if (otaBusy) return sendJson(409, "{\"error\":\"updating\"}");
    sendJson(200, "{}");
    delay(300);
    ESP.restart();
  });
  web.begin();
  std::string url = "http://" + std::string(WiFi.localIP().toString().c_str());
  lastReq = millis();
  for (uint32_t shown = 0;;) {
    web.handleClient();
    if (otaWanted) {  // ne revient pas : redémarre à la fin (réussite ou échec), la page lit l'état entre-temps
      otaBusy = true;
      otaInstall(otaVer, [] { server->handleClient(); });
    }
    M5Dial.update();
    if (M5Dial.BtnA.wasReleased() || millis() - lastReq > IDLE_MS || WiFi.status() != WL_CONNECTED) {
      show("Web UI", "Restarting...");
      delay(500);
      ESP.restart();
    }
    if (millis() - shown > 1000) {  // adresse à taper dans le navigateur du téléphone
      show("Open on the phone", url, -1, "Press = done");
      shown = millis();
    }
    delay(2);
  }
}

// Accolades et crochets bien appariés : un "]" oublié rendait toute la configuration illisible pour la page.
static bool jsonBalanced(const std::string& s) {
  std::string open;
  bool quoted = false;
  for (size_t i = 0; i < s.size(); i++) {
    char c = s[i];
    if (quoted) {
      if (c == '\\') i++;
      else if (c == '"') quoted = false;
    } else if (c == '"') quoted = true;
    else if (c == '{' || c == '[') open += c;
    else if (c == '}' || c == ']') {
      if (open.empty() || open.back() != (c == '}' ? '{' : '[')) return false;
      open.pop_back();
    }
  }
  return open.empty() && !quoted;
}

void webuiSelfTest() {
  assert(!jsonBalanced("{\"a\":[1,\"b\":2}") && jsonBalanced("{\"a\":[1],\"b\":\"]\\\"\"}"));
  assert(jsonBalanced(configJson()));
  assert(jsonStr("a\"b\\c\n") == "\"a\\\"b\\\\c\\u000a\"");
  Settings keep = settings;
  std::string err;
  long v = 0;
  assert(!num("{\"briDay\":150}", "briDay", 5, 100, v, err) && err == "briDay");  // hors limites : refusé
  err.clear();
  assert(!num("{\"x\":1}", "briDay", 5, 100, v, err) && err.empty());           // absent : rien
  assert(num("{\"briDay\":40,\"y\":1}", "briDay", 5, 100, v, err) && v == 40);
  assert(configApply("{\"briDay\":40,\"accent\":99}") == "accent" && settings.briDay == keep.briDay);  // rien appliqué
  assert(configApply("{\"pageOrder\":\"001234\"}") == "pageOrder" && !memcmp(settings.pageOrder, keep.pageOrder, PAGE_COUNT));
  assert(configApply("{\"briNight\":80}") == "briNight" && settings.briNight == keep.briNight);  // pas dans la liste
  assert(configJson().find("\"briNight\":[5,10,15,20,30,40,50]") != std::string::npos);        // listes pour la page
  assert(configApply("{\"briDay\":40,\"sc1\":\"Bad|9|0|0|0|50|-1\"}") == "sc1" && settings.briDay == keep.briDay);
}
