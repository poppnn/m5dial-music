// Page Phares (tous les firmwares) : les modes du relais (jusqu'à 8, seulement ceux qui ont un fichier) en arcs autour
// de l'anneau. La molette (ou un glissement) choisit le mode, l'appui l'envoie au relais. Arc d'accent = dernier mode
// envoyé (gardé à l'extinction), arc blanc = mode choisi pas encore envoyé. Noms : ceux donnés dans la Web UI du relais.
#include <algorithm>
#include "pages.h"
#include "../anim.h"
#include "../display.h"
#include "../lights.h"
#include "../ui.h"

static int sel = -1, shownSel = 0;  // mode choisi (numéro d'emplacement du relais) ; -1 : le dernier envoyé
static uint32_t sentAt = 0;

// Modes affichés : ceux qui ont un nom. Aucun (relais jamais vu, ou vide) : les 4 premiers emplacements.
static int modeList(int* out) {
  int n = 0;
  for (int m = 0; m < LIGHT_MODES; m++)
    if (!lightsName(m).empty()) out[n++] = m;
  if (!n)
    for (; n < 4; n++) out[n] = n;
  return n;
}

static int find(const int* list, int n, int mode) {  // rang du mode dans la liste, -1 s'il n'y est pas
  for (int i = 0; i < n; i++)
    if (list[i] == mode) return i;
  return -1;
}

static int posOf(const int* list, int n, int mode) { return std::max(0, find(list, n, mode)); }

static std::string label(int m) {
  std::string n = lightsName(m);
  return n.empty() && !lightsConnected() ? "Mode " + std::to_string(m + 1) : n;
}

static bool draw(float) {
  const int c = 120;
  uint32_t now = millis();
  int list[LIGHT_MODES], n = modeList(list), sent = lightsSent();
  if (find(list, n, sel) < 0) sel = find(list, n, sent) >= 0 ? sent : list[0];  // au début, ou mode retiré du relais
  if (!slideOutPhase) shownSel = sel;
  float seg = 360.f / n, gap = n > 4 ? 4 : 6;
  for (int i = 0; i < n; i++) {
    int m = list[i];
    Paint p = m == sent ? GRAD : m == sel ? solid(UI_INK) : solid(UI_SURFACE2);
    uiArc(112, m == sel ? 8 : 6, -90 + i * seg + gap, seg - 2 * gap, p);
  }
  uiText("HEADLIGHTS", c, 40, F_CAPTION, UI_INK3);
  float keep = uiAlpha;
  uiAlpha *= slideAlpha;
  int off = (int)slideOff;
  std::string name = label(shownSel);
  bool empty = name.empty();
  uiText(empty ? "Empty" : uiFit(name, 170, F_TITLE), c + off, 104, F_TITLE, empty ? UI_INK3 : UI_INK);
  char cap[24];
  snprintf(cap, sizeof(cap), "MODE %d / %d", posOf(list, n, shownSel) + 1, n);
  uiText(cap, c + off, 136, F_CAPTION, UI_INK3);
  uiAlpha = keep;
  bool conn = lightsConnected(), justSent = sent == sel && now - sentAt < 1500;
  float up = lightsUpdateProgress();
  std::string st = lightsUpdateStatus();
  std::string chip = up >= 0 ? "Updating relay " + std::to_string((int)(up * 100)) + "%"
                     : !st.empty() ? st
                     : !conn ? (lightsBusy() ? "Connecting..." : "Disconnected")
                     : justSent ? "Sent" : sel == sent ? "Active" : empty ? "No file on the relay" : "Press to send";
  uiChip(190, chip.c_str(), up >= 0 || conn ? UI_POSITIVE : UI_NEGATIVE);
  return justSent || up >= 0 || !st.empty();  // "Sent" redevient "Active" à l'heure ; progression suivie
}

static void select(int dir) {
  int list[LIGHT_MODES], n = modeList(list);
  sel = list[(posOf(list, n, sel) + dir + n) % n];
  startSlide(-dir, false);  // mode suivant : le nom part vers la gauche
}

static void wheel(int detents) {
  if (detents) select(detents > 0 ? 1 : -1);
}

static void click() {
  if (lightsSend(sel)) sentAt = millis();
}

static void swipeX(int dir) { select(-dir); }  // glisser vers la gauche = mode suivant

extern const PageOps lightsPage = {draw, wheel, click, swipeX, nullptr, nullptr};
