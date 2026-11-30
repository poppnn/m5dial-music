// Page Réglages (design M5Dial Fluid, sélecteur courbé) : molette = choisir une ligne (les lignes glissent avec un
// ressort) ; appui = modifier (molette = valeur, enregistrée aussitôt), appui = terminer. Lignes "Mise à jour", "Oublier" / "Tout effacer" : premier appui = confirmation, second = action.
// Quitter la page annule une édition ou une confirmation en cours.
#include <vector>
#include "pages.h"
#include "../anim.h"
#include "../ble_phone.h"
#include "../display.h"
#include "../ota.h"
#include "../settings.h"
#include "../ui.h"
#include "../webui.h"

enum { IT_ENC, IT_DIM, IT_SLEEP, IT_BRI_DAY, IT_BRI_NIGHT, IT_MODE, IT_NIGHT_FROM, IT_NIGHT_TO, IT_NOTIF, IT_ACCENT, IT_HAPTIC, IT_VALUES,
       IT_UPDATE = IT_VALUES, IT_WEBUI, IT_DEV0 };  // puis les appareils

static const uint16_t DIM_OPTS[] = {0, 10, 20, 30, 60, 120};   // s
static const uint16_t SLEEP_OPTS[] = {0, 5, 10, 20, 30, 60};   // min
static const uint8_t BRI_DAY_OPTS[] = {10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
static const uint8_t BRI_NIGHT_OPTS[] = {5, 10, 15, 20, 30, 40, 50};
#define COUNT(a) (int)(sizeof(a) / sizeof(a[0]))

static int sel = 0;
static bool editing = false, confirming = false;

template <typename T>
static int nearest(const T* opts, int n, int v) {  // index de l'option la plus proche (valeur NVS hors table)
  int best = 0;
  for (int i = 1; i < n; i++) if (abs(opts[i] - v) < abs(opts[best] - v)) best = i;
  return best;
}

static int optCount(int it) {
  switch (it) {
    case IT_HAPTIC: return 2;
    case IT_MODE: case IT_NOTIF: return 3;
    case IT_ACCENT: return ACCENT_COUNT;
    case IT_NIGHT_FROM: case IT_NIGHT_TO: return 24;
    case IT_ENC: return 4;
    case IT_DIM: return COUNT(DIM_OPTS);
    case IT_SLEEP: return COUNT(SLEEP_OPTS);
    case IT_BRI_DAY: return COUNT(BRI_DAY_OPTS);
    default: return COUNT(BRI_NIGHT_OPTS);
  }
}

static int optIndex(int it) {
  switch (it) {
    case IT_HAPTIC: return settings.haptic;
    case IT_NOTIF: return settings.notifMode;
    case IT_ACCENT: return settings.accent;
    case IT_MODE: return settings.briMode;
    case IT_NIGHT_FROM: return settings.nightFrom;
    case IT_NIGHT_TO: return settings.nightTo;
    case IT_ENC: return settings.encSteps - 1;
    case IT_DIM: return nearest(DIM_OPTS, COUNT(DIM_OPTS), settings.dimAfterS);
    case IT_SLEEP: return nearest(SLEEP_OPTS, COUNT(SLEEP_OPTS), settings.sleepAfterMin);
    case IT_BRI_DAY: return nearest(BRI_DAY_OPTS, COUNT(BRI_DAY_OPTS), settings.briDay);
    default: return nearest(BRI_NIGHT_OPTS, COUNT(BRI_NIGHT_OPTS), settings.briNight);
  }
}

static void setOpt(int it, int i) {
  switch (it) {
    case IT_HAPTIC: settings.haptic = i; break;
    case IT_MODE: settings.briMode = i; break;
    case IT_NOTIF: settings.notifMode = i; break;
    case IT_ACCENT: settings.accent = i; break;
    case IT_NIGHT_FROM: settings.nightFrom = i; break;
    case IT_NIGHT_TO: settings.nightTo = i; break;
    case IT_ENC: settings.encSteps = i + 1; break;
    case IT_DIM: settings.dimAfterS = DIM_OPTS[i]; break;
    case IT_SLEEP: settings.sleepAfterMin = SLEEP_OPTS[i]; break;
    case IT_BRI_DAY: settings.briDay = BRI_DAY_OPTS[i]; break;
    default: settings.briNight = BRI_NIGHT_OPTS[i]; break;
  }
  settingsSave();  // NVS n'écrit que les valeurs qui ont changé
}

static void valueText(int it, char* b, size_t n) {
  int i = optIndex(it);
  switch (it) {
    case IT_HAPTIC: snprintf(b, n, "%s", i ? "On" : "Off"); break;
    case IT_NOTIF: snprintf(b, n, "%s", i == NOTIF_FULL ? "Full" : i == NOTIF_SENDER ? "Sender" : "Off"); break;
    case IT_ACCENT: snprintf(b, n, "%s", ACCENT_NAMES[i]); break;
    case IT_MODE: snprintf(b, n, "%s", i == 2 ? (settingsNight() ? "Auto (night)" : "Auto (day)") : i ? "Night" : "Day"); break;
    case IT_NIGHT_FROM: case IT_NIGHT_TO: snprintf(b, n, "%d:00", i); break;
    case IT_ENC: snprintf(b, n, "%d pulse%s", i + 1, i ? "s" : ""); break;
    case IT_DIM: if (DIM_OPTS[i]) snprintf(b, n, "%u s", DIM_OPTS[i]); else snprintf(b, n, "Never"); break;
    case IT_SLEEP: if (SLEEP_OPTS[i]) snprintf(b, n, "%u min", SLEEP_OPTS[i]); else snprintf(b, n, "Never"); break;
    case IT_BRI_DAY: snprintf(b, n, "%u %%", BRI_DAY_OPTS[i]); break;
    default: snprintf(b, n, "%u %%", BRI_NIGHT_OPTS[i]); break;
  }
}

static const char* LABELS[IT_VALUES] = {"Wheel", "Dim after", "Power off", "Day level",
                                        "Night level", "Brightness", "Night from", "Night until", "Notifs", "Accent",
                                        "Click"};

// Lignes : réglages, "Mise à jour", puis un "Oublier" par appareil appairé, puis "Tout effacer" (s'il y en a).
static int itemCount(int bonds) { return IT_DEV0 + (bonds ? bonds + 1 : 1); }

static Spring scrollS;
// Hotspot et noms des appareils : lus dans la NVS (flash) au plus une fois par seconde, pas à chaque image.
static std::string wifiName;
static std::vector<std::pair<std::string, std::string>> devs;  // adresse, nom affiché

static void readNames() {
  std::string ssid, pass;
  wifiName = wifiLoad(ssid, pass) ? ssid : "Wi-Fi\xE2\x80\xA6";
  devs.clear();
  for (int i = 0; i < NimBLEDevice::getNumBonds(); i++) {
    std::string a = NimBLEDevice::getBondedAddress(i).toString(), name = bondName(a);
    devs.push_back({a, name.empty() ? a.substr(9) : name});
  }
}

static PickRow rowAt(int i, int bonds, const std::string& peer) {
  PickRow r;
  char val[40];
  if (i < IT_VALUES) {
    r.label = LABELS[i];
    valueText(i, val, sizeof(val));
    r.value = val;
  } else if (i == IT_UPDATE) {  // partage de connexion enregistré (choisi à la molette ou depuis le web flasher)
    r.label = "Update";
    r.value = wifiName;
  } else if (i == IT_WEBUI) {  // réglages, image de démarrage... depuis le navigateur du téléphone
    r.label = "Web UI";
    r.value = "Phone";
  } else if (!bonds) {
    r.label = "Devices";
    r.value = "None";
  } else if (i - IT_DEV0 < bonds) {  // un appareil appairé
    r.label = "Forget";
    r.value = devs[i - IT_DEV0].second;
    if (devs[i - IT_DEV0].first == peer) r.valueColor = UI_POSITIVE;  // appareil connecté
  } else {
    r.label = "Erase all";
    snprintf(val, sizeof(val), "%d device%s", bonds, bonds > 1 ? "s" : "");
    r.value = val;
  }
  return r;
}

static bool draw(float dt) {
  // Une image s'est faite sans cette page (autre page, appel, écran de démarrage) : la page a été quittée. Sinon, au
  // retour, le premier appui ou tap lançait "Tout effacer" (ou Oublier, Update...) confirmé bien avant.
  static uint32_t prevFrame = 0, readAt = 0;
  if (frameNo != prevFrame + 1) editing = confirming = false;
  prevFrame = frameNo;
  uint32_t now = millis();
  if (!readAt || now - readAt > 1000 || (int)devs.size() != NimBLEDevice::getNumBonds()) {  // ou appairage, oubli
    readNames();
    readAt = now;
  }
  int bonds = devs.size(), n = itemCount(bonds);  // la liste lue, pas celle du moment : rowAt indexe devs
  if (sel >= n) sel = n - 1;
  std::string peer = connectedPeer();
  bool moving = scrollS.step(sel, dt, 280, 26);
  bool danger = confirming && sel >= IT_DEV0 && (bonds == 0 || sel - IT_DEV0 >= bonds);
  PickState st = editing ? PICK_EDIT : danger ? PICK_DANGER : confirming ? PICK_CONFIRM : PICK_BROWSE;
  uiPicker("Settings", n, scrollS.x, [&](int i) { return rowAt(i, bonds, peer); }, st);
  return moving;
}

static void wheel(int detents) {
  confirming = false;
  if (editing) {
    setOpt(sel, constrain(optIndex(sel) + detents, 0, optCount(sel) - 1));
  } else {
    sel = constrain(sel + detents, 0, itemCount(devs.size()) - 1);
  }
}

static void click() {
  int bonds = NimBLEDevice::getNumBonds();
  if (sel < IT_VALUES) { editing = !editing; return; }
  if (sel != IT_UPDATE && sel != IT_WEBUI && !bonds) return;
  if (!confirming) { confirming = true; return; }
  confirming = false;
  if (sel == IT_UPDATE) otaRun();  // ne revient pas : redémarre à la fin
  else if (sel == IT_WEBUI) webuiRun();  // idem
  else if (sel - IT_DEV0 < bonds) forgetBond(NimBLEDevice::getBondedAddress(sel - IT_DEV0));
  else forgetAllBonds();
}

static void swipeX(int) { editing = confirming = false; }

extern const PageOps settingsPage = {draw, wheel, click, swipeX};
