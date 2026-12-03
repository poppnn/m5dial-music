#include <Preferences.h>
#include "settings.h"
#include "config.h"
#include "clock.h"

Settings settings = {ENC_STEPS_PER_DETENT, DIM_AFTER_MS / 1000, SLEEP_AFTER_MS / 60000, 50, 15, 0, 21, 7,
                     NOTIF_SENDER, 0, 1, {PAGE_MUSIC, PAGE_LIGHTS, PAGE_LED, PAGE_CHRONO, PAGE_CLOCK, PAGE_SYS, PAGE_SET}};
// Design system M5Dial Fluid : dégradé accent-a (haut de l'écran) -> accent-b (bas). Le texte d'accent utilise a.
const uint32_t ACCENT_RGB[][2] = {{0xff7a45, 0xff2e7e}, {0x3ee0ff, 0x4a6dff}, {0xd4ff4a, 0x2fe39a},
                                  {0xffd84a, 0xff8f3d}, {0xffb3c2, 0xff4d6d}, {0xffffff, 0x9d9dab}};
const char* const ACCENT_NAMES[] = {"Ember", "Ocean", "Lime", "Gold", "Rose", "Mono"};
const int ACCENT_COUNT = sizeof(ACCENT_RGB) / sizeof(ACCENT_RGB[0]);
static Preferences prefs;

// Ordre enregistré par un firmware d'avant la page Phares (6 pages) : gardé, Phares inséré juste après la musique.
static std::string pageOrderUpgrade(std::string s) {
  size_t m = s.find('0' + PAGE_MUSIC);
  return m == std::string::npos ? s : s.insert(m + 1, 1, (char)('0' + PAGE_LIGHTS));
}

void settingsLoad() {
  prefs.begin("m5dial", false);  // reste ouvert : écritures rares (validation d'un réglage, connexion)
  settings.encSteps = constrain(prefs.getUChar("encSteps", settings.encSteps), 1, 4);
  settings.dimAfterS = prefs.getUShort("dimS", settings.dimAfterS);
  settings.sleepAfterMin = prefs.getUShort("sleepM", settings.sleepAfterMin);
  settings.briDay = constrain(prefs.getUChar("briD", settings.briDay), 5, 100);
  settings.briNight = constrain(prefs.getUChar("briN", settings.briNight), 5, 100);
  settings.briMode = min<uint8_t>(prefs.getUChar("briMode", settings.briMode), 2);
  settings.nightFrom = prefs.getUChar("nightFrom", settings.nightFrom) % 24;
  settings.nightTo = prefs.getUChar("nightTo", settings.nightTo) % 24;
  // Ancien réglage booléen "notifTxt" (texte affiché ou non) : repris comme app + expéditeur / tout
  settings.notifMode = prefs.isKey("notifMode") ? min<uint8_t>(prefs.getUChar("notifMode"), NOTIF_FULL)
                       : prefs.getBool("notifTxt", false) ? NOTIF_FULL : NOTIF_SENDER;
  settings.accent = prefs.getUChar("accent", 0) % ACCENT_COUNT;
  settings.haptic = prefs.getUChar("haptic", settings.haptic) ? 1 : 0;
  uint8_t order[PAGE_COUNT];
  size_t n = prefs.getBytesLength("pages");
  // Absent, ou d'un firmware qui avait d'autres pages (taille ou contenu différents) : ordre par défaut
  if ((n == PAGE_COUNT || n == PAGE_COUNT - 1) && prefs.getBytes("pages", order, n) == n) {
    std::string s;
    for (size_t i = 0; i < n; i++) s += (char)('0' + (order[i] < 10 ? order[i] : 9));
    if (n == PAGE_COUNT - 1) s = pageOrderUpgrade(s);
    if (pageOrderParse(s, order)) memcpy(settings.pageOrder, order, PAGE_COUNT);
  }
}

bool pageOrderParse(const std::string& s, uint8_t* order) {
  if (s.size() != PAGE_COUNT) return false;
  uint8_t seen = 0, tmp[PAGE_COUNT];
  for (int i = 0; i < PAGE_COUNT; i++) {
    int p = s[i] - '0';
    if (p < 0 || p >= PAGE_COUNT || seen & 1 << p) return false;
    seen |= 1 << p;
    tmp[i] = p;
  }
  memcpy(order, tmp, PAGE_COUNT);
  return true;
}

std::string pageOrderText(const uint8_t* order) {
  std::string s;
  for (int i = 0; i < PAGE_COUNT; i++) s += (char)('0' + (order[i] < 10 ? order[i] : 9));
  return s;
}

void settingsSave() {
  prefs.putUChar("encSteps", settings.encSteps);
  prefs.putUShort("dimS", settings.dimAfterS);
  prefs.putUShort("sleepM", settings.sleepAfterMin);
  prefs.putUChar("briD", settings.briDay);
  prefs.putUChar("briN", settings.briNight);
  prefs.putUChar("briMode", settings.briMode);
  prefs.putUChar("nightFrom", settings.nightFrom);
  prefs.putUChar("nightTo", settings.nightTo);
  prefs.putUChar("notifMode", settings.notifMode);
  prefs.putUChar("accent", settings.accent);
  prefs.putUChar("haptic", settings.haptic);
  uint8_t old[PAGE_COUNT];
  if (prefs.getBytesLength("pages") != PAGE_COUNT || prefs.getBytes("pages", old, PAGE_COUNT) != PAGE_COUNT ||
      memcmp(old, settings.pageOrder, PAGE_COUNT))  // putBytes réécrit même sans changement
    prefs.putBytes("pages", settings.pageOrder, PAGE_COUNT);
}

// Plage de nuit qui peut passer minuit (21 h -> 7 h) ou non (1 h -> 5 h).
static bool inNight(int h, int from, int to) { return from > to ? h >= from || h < to : h >= from && h < to; }

bool settingsNight() {
  if (settings.briMode != 2) return settings.briMode == 1;
  tm t;
  return clockNow(t) && inNight(t.tm_hour, settings.nightFrom, settings.nightTo);  // heure inconnue : jour
}

uint8_t settingsBacklight() { return (settingsNight() ? settings.briNight : settings.briDay) * 255 / 100; }

void settingsSelfTest() {
  assert(inNight(23, 21, 7) && inNight(3, 21, 7) && !inNight(12, 21, 7) && !inNight(7, 21, 7));
  assert(inNight(2, 1, 5) && !inNight(6, 1, 5));
  uint8_t o[PAGE_COUNT] = {};
  std::string x = "6";  // page Phares
  assert(pageOrderUpgrade("530124") == "5306124" && pageOrderUpgrade("123450") == "1234506");  // ancien ordre gardé
  assert(pageOrderParse("530124" + x, o) && o[0] == 5 && o[5] == 4 && pageOrderText(o) == "530124" + x);
  assert(!pageOrderParse("530125" + x, o) && !pageOrderParse("53012", o) && !pageOrderParse("53012a" + x, o));
  assert(!pageOrderParse("012347" + x, o) && o[0] == 5);  // refusé : rien de modifié
}

LedState ledStateLoad() {
  return {prefs.getUChar("ledCol", 0), prefs.getUShort("ledHue", 0), prefs.getBool("ledCus", false),
          prefs.getUChar("ledBri", 100)};
}

void ledStateSave(const LedState& s) {
  prefs.putUChar("ledCol", s.color);
  prefs.putUShort("ledHue", s.hue);
  prefs.putBool("ledCus", s.custom);
  prefs.putUChar("ledBri", s.bri);
}

bool wifiLoad(std::string& ssid, std::string& pass) {
  ssid = prefs.getString("wifiS", "").c_str();
  pass = prefs.getString("wifiP", "").c_str();
  return !ssid.empty();
}

void wifiSave(const char* ssid, const char* pass) {
  prefs.putString("wifiS", ssid);
  prefs.putString("wifiP", pass);
}

void bondForgetLater(const std::string& id) {
  String s = prefs.getString("bondDel", "");
  if (s.length() + id.size() + 1 <= 200) prefs.putString("bondDel", s + id.c_str() + ",");
}

std::string bondForgetTake() {
  if (!prefs.isKey("bondDel")) return "";
  std::string s = prefs.getString("bondDel").c_str();
  prefs.remove("bondDel");
  return s;
}

// Clé NVS (15 caractères max) : "n" + adresse sans les ":" = 13 caractères.
static String bondKey(const std::string& addr) {
  String k = "n";
  for (char c : addr) if (c != ':') k += c;
  return k;
}

void bondNameSave(const std::string& addr, const std::string& name) {
  if (!name.empty() && bondName(addr) != name) prefs.putString(bondKey(addr).c_str(), name.c_str());
}

std::string bondName(const std::string& addr) {
  String k = bondKey(addr);
  return prefs.isKey(k.c_str()) ? prefs.getString(k.c_str()).c_str() : "";
}
