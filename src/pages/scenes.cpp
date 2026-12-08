// Page Scènes : jusqu'à 4 scènes réglées dans la Web UI (couleur et luminosité des LED, ou LED éteintes, et un mode des
// phares). Molette ou glissement = scène, appui = l'appliquer. Le M5Dial se connecte alors à la barre LED, envoie, puis
// au relais : une connexion à la fois (deux en même temps faisaient planter la pile Bluetooth), d'où l'ordre fixe.
#include <assert.h>
#include <algorithm>
#include "pages.h"
#include "../anim.h"
#include "../app.h"
#include "../display.h"
#include "../govee.h"
#include "../lights.h"
#include "../settings.h"
#include "../ui.h"

#define STEP_TIMEOUT_MS 20000  // par appareil : connexion (scan compris) et envoi
#define RESULT_MS       5000   // résultat affiché ensuite

static int sel = 0, shownSel = 0, applied = -1;
static int phase = 0;  // 0 rien, 1 LED, 2 phares (= sceneWants)
static int8_t modeWanted = -1;
static uint32_t phaseAt = 0, doneAt = 0;
static bool ledFail = false, relayFail = false;

int sceneWants() { return phase; }

static int sceneList(int* out) {
  int n = 0;
  for (int i = 0; i < SCENE_COUNT; i++)
    if (scenes[i].name[0]) out[n++] = i;
  return n;
}

static void next(uint32_t now) {
  phase = phase == 1 && modeWanted >= 0 ? 2 : 0;
  phaseAt = now;
  if (!phase) doneAt = stamp(now);
  dirty = true;
}

static void apply(int i, uint32_t now) {
  const Scene& s = scenes[i];
  if (s.led == SCENE_LED_ON) {
    ledCustom = s.custom;
    if (s.custom) ledHue = s.hue;
    else ledColor = s.color;
    ledBri = s.bri;
    goveePower(true);
    goveeColorChanged();  // couleur et luminosité mémorisées comme depuis la page LED
  } else if (s.led == SCENE_LED_OFF) {
    goveePower(false);
  }
  modeWanted = s.mode;
  if (s.mode >= 0) lightsSendLater(s.mode);
  ledFail = relayFail = false;
  applied = i;
  phase = s.led != SCENE_LED_KEEP ? 1 : s.mode >= 0 ? 2 : 0;  // rien pour les LED : directement les phares
  phaseAt = now;
  if (!phase) doneAt = stamp(now);
  dirty = true;
}

void sceneService(uint32_t now) {
  if (phase == 1) {
    if (goveeSettled()) next(now);
    else if (now - phaseAt > STEP_TIMEOUT_MS) { ledFail = true; next(now); }
  } else if (phase == 2) {
    if (!lightsPending()) { relayFail = lightsPendingResult() != 1; next(now); }  // un seul essai, déjà fait
    else if (now - phaseAt > STEP_TIMEOUT_MS) { lightsSendLater(-1); relayFail = true; next(now); }
  }
}

void sceneSelfTest() {
  int keep = phase;
  int8_t keepMode = modeWanted;
  phase = 1; modeWanted = 2;
  next(0);
  assert(phase == 2);  // LED, puis phares
  modeWanted = -1; phase = 1;
  next(0);
  assert(phase == 0 && doneAt);  // pas de mode : fini après les LED
  phase = keep; modeWanted = keepMode; doneAt = 0;
}

// Résumé d'une scène : "Red 20 % · Yellow" (LED, puis nom du mode des phares)
static std::string summary(const Scene& s) {
  std::string o;
  if (s.led == SCENE_LED_OFF) o = "LEDs off";
  else if (s.led == SCENE_LED_ON)
    o = (s.custom ? "Hue " + std::to_string(s.hue) + "\xC2\xB0" : std::string(LED_COLORS[s.color].name)) + " " +
        std::to_string(s.bri) + " %";
  if (s.mode >= 0) {
    std::string m = lightsName(s.mode);
    o += (o.empty() ? "" : " \xC2\xB7 ") + (m.empty() ? "Mode " + std::to_string(s.mode + 1) : m);
  }
  return o.empty() ? "Does nothing" : o;
}

static bool draw(float) {
  const int c = 120;
  uint32_t now = millis();
  int list[SCENE_COUNT], n = sceneList(list);
  uiText("SCENES", c, 40, F_CAPTION, UI_INK3);
  if (!n) {
    uiText("No scenes", c, 104, F_TITLE, UI_INK3);
    uiText(uiFit("Set them up in the Web UI", 170, F_SMALL), c, 136, F_SMALL, UI_INK3);
    return false;
  }
  int pos = std::find(list, list + n, sel) - list;
  if (pos == n) { pos = 0; sel = list[0]; }  // scène supprimée dans la Web UI
  if (!slideOutPhase) shownSel = sel;
  float seg = 360.f / n;
  for (int i = 0; i < n; i++) {
    Paint p = list[i] == applied ? GRAD : list[i] == sel ? solid(UI_INK) : solid(UI_SURFACE2);
    uiArc(112, list[i] == sel ? 8 : 6, -90 + i * seg + 6, seg - 12, p);
  }
  float keep = uiAlpha;
  uiAlpha *= slideAlpha;
  int off = (int)slideOff;
  const Scene& s = scenes[shownSel];
  uiText(uiFit(s.name, 170, F_TITLE), c + off, 100, F_TITLE, UI_INK);
  uiText(uiFit(summary(s), 160, F_SMALL), c + off, 132, F_SMALL, UI_INK2);
  char cap[24];
  snprintf(cap, sizeof(cap), "SCENE %d / %d", (int)(std::find(list, list + n, shownSel) - list) + 1, n);
  uiText(cap, c + off, 156, F_CAPTION, UI_INK3);
  uiAlpha = keep;
  bool result = doneAt && now - doneAt < RESULT_MS, fail = ledFail || relayFail;
  const char* chip = phase == 1 ? "LEDs..." : phase == 2 ? "Headlights..."
                     : !result ? "Press to apply"
                     : ledFail && relayFail ? "Nothing found" : ledFail ? "LEDs not found"
                     : relayFail ? "Headlights not sent" : "Done";
  if (phase || result) uiChip(190, chip, phase || !fail ? UI_POSITIVE : UI_NEGATIVE);
  else uiChip(190, chip);
  return phase || result;
}

static void select(int dir) {
  int list[SCENE_COUNT], n = sceneList(list);
  if (!n) return;
  int pos = std::find(list, list + n, sel) - list;
  sel = list[((pos == n ? 0 : pos) + dir + n) % n];
  startSlide(-dir, false);
}

static void wheel(int detents) {
  if (detents) select(detents > 0 ? 1 : -1);
}

static void click() {
  if (!phase && scenes[sel].name[0]) apply(sel, millis());  // pendant un envoi : ignoré
}

static void swipeX(int dir) { select(-dir); }

extern const PageOps scenesPage = {draw, wheel, click, swipeX, nullptr, nullptr};
