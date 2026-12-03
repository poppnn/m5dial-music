// Page Phares (firmware "iPhone + phares") : les 4 modes des ampoules en 4 arcs autour de l'anneau. La molette (ou un
// glissement) choisit le mode, l'appui l'envoie au relais. Arc d'accent = dernier mode envoyé, arc blanc = mode choisi
// pas encore envoyé. Noms des modes : ceux donnés dans la Web UI du relais.
#ifdef TARGET_HEADLIGHTS
#include "pages.h"
#include "../anim.h"
#include "../display.h"
#include "../lights.h"
#include "../ui.h"

static int sel = 0, shownSel = 0;
static int sent = -1;  // dernier mode envoyé (les ampoules ne renvoient pas leur état)
static uint32_t sentAt = 0;

static std::string label(int m) {
  std::string n = lightsName(m);
  return n.empty() && !lightsConnected() ? "Mode " + std::to_string(m + 1) : n;
}

static bool draw(float) {
  const int c = 120;
  uint32_t now = millis();
  if (!slideOutPhase) shownSel = sel;
  for (int m = 0; m < LIGHT_MODES; m++) {
    Paint p = m == sent ? GRAD : m == sel ? solid(UI_INK) : solid(UI_SURFACE2);
    uiArc(112, m == sel ? 8 : 6, -90 + m * 90 + 6, 78, p);
  }
  uiText("HEADLIGHTS", c, 40, F_CAPTION, UI_INK3);
  float keep = uiAlpha;
  uiAlpha *= slideAlpha;
  int off = (int)slideOff;
  std::string n = label(shownSel);
  bool empty = n.empty();
  uiText(empty ? "Empty" : uiFit(n, 170, F_TITLE), c + off, 104, F_TITLE, empty ? UI_INK3 : UI_INK);
  char cap[24];
  snprintf(cap, sizeof(cap), "MODE %d / %d", shownSel + 1, LIGHT_MODES);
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
  sel = (sel + dir + LIGHT_MODES) % LIGHT_MODES;
  startSlide(-dir, false);  // mode suivant : le nom part vers la gauche
}

static void wheel(int detents) {
  if (detents) select(detents > 0 ? 1 : -1);
}

static void click() {
  if (lightsSend(sel)) { sent = sel; sentAt = millis(); }
}

static void swipeX(int dir) { select(-dir); }  // glisser vers la gauche = mode suivant

extern const PageOps lightsPage = {draw, wheel, click, swipeX, nullptr, nullptr};
#endif
