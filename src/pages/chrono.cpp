// Page Minuteur (design M5Dial Fluid ; elle remplace le chrono, même place dans l'ordre des pages) : temps restant en
// grands chiffres, arc = part restante. Molette = ± 1 min (avant le départ : la durée), appui = départ / pause,
// glissement = remise à la durée choisie. À zéro, il sonne sur n'importe quelle page (écran rallumé) jusqu'au
// prochain geste, 1 min au plus.
#include <M5Dial.h>
#include <algorithm>
#include <assert.h>
#include "pages.h"
#include "../app.h"
#include "../display.h"
#include "../settings.h"
#include "../ui.h"

#define MIN_MS     60000u
#define MAX_MS     (180 * MIN_MS)
#define RING_MS    60000u  // sonnerie coupée seule au bout d'une minute
#define BEEP_EVERY 700u

static uint32_t totalMs = 5 * MIN_MS, remainMs = 5 * MIN_MS;  // durée choisie ; restant quand il ne tourne pas
static uint32_t endAt = 0, ringAt = 0;
static bool running = false, ringing = false;

bool timerActive() { return running || ringing; }

static uint32_t remaining(uint32_t now) { return running ? (int32_t)(endAt - now) > 0 ? endAt - now : 0 : remainMs; }

void timerService(uint32_t now) {
  if (running && remaining(now) == 0) {
    running = false;
    remainMs = 0;
    ringing = true;
    ringAt = stamp(now);
    lastInput = now;  // écran rallumé
    dirty = true;
  }
  if (!ringing) return;
  // Un vrai geste après le début coupe la sonnerie (pas une notification ni un appel, qui rallument aussi l'écran)
  if ((int32_t)(lastGesture - ringAt) > 0 || now - ringAt > RING_MS) {
    ringing = false;
    dirty = true;
    return;
  }
  static uint32_t lastBeep = 0;
  if (now - lastBeep >= BEEP_EVERY) {
    lastBeep = now;
    M5Dial.Speaker.tone(2600, 200);
  }
}

void timerSelfTest() {
  uint32_t keepT = totalMs, keepR = remainMs, keepE = endAt;
  bool keepRun = running;
  running = true;
  endAt = 1000;
  assert(remaining(400) == 600 && remaining(1000) == 0 && remaining(5000) == 0);  // jamais "négatif" (≈ 49 jours)
  totalMs = keepT; remainMs = keepR; endAt = keepE; running = keepRun;
}

static bool draw(float) {
  const int c = 120;
  uint32_t now = millis(), ms = remaining(now), s = (ms + 999) / 1000;  // arrondi au-dessus : 00:00 seulement à la fin
  uiValueArc(totalMs ? ms / (float)totalMs : 0, running ? GRAD : solid(ringing ? UI_NEGATIVE : UI_INK2));
  uiText("TIMER", c, 64, F_CAPTION, UI_INK3);
  char b[16];
  if (s >= 3600) snprintf(b, sizeof(b), "%u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
  else snprintf(b, sizeof(b), "%02u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
  bool blink = ringing && now / 400 % 2;
  uint16_t ink = blink ? UI_INK3 : UI_INK;
  if (s >= 3600) {  // H:MM:SS : réduit pour tenir entre les bords
    uiFont(F_DISPLAY, b);
    canvas.setTextSize(0.82f);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(uiCol(ink));
    canvas.drawString(b, c, 110);
    canvas.setTextSize(1);
  } else {
    uiText(b, c, 110, F_DISPLAY, ink);
  }
  snprintf(b, sizeof(b), "SET %u MIN", (unsigned)(totalMs / MIN_MS));
  uiText(b, c, 148, F_CAPTION, UI_INK3);
  uint16_t acc = rgb565(ACCENT_RGB[settings.accent][0]);
  if (ringing) uiChip(188, "Time's up", UI_NEGATIVE, UI_NEGATIVE);
  else if (running) uiChip(188, "Running", acc, acc);
  else uiChip(188, ms == totalMs ? "Turn to set, press to start" : ms ? "Paused" : "Swipe to reset");
  return running || ringing;
}

static void wheel(int detents) {
  uint32_t now = millis(), r = remaining(now);
  bool fresh = !running && remainMs == totalMs;  // pas encore lancé : la molette règle la durée
  int64_t v = (int64_t)r + (int64_t)detents * MIN_MS;
  v = std::max<int64_t>(fresh ? MIN_MS : 0, std::min<int64_t>(MAX_MS, fresh ? v / MIN_MS * MIN_MS : v));
  if (fresh) totalMs = v;
  totalMs = std::max<uint32_t>(totalMs, v);
  if (running) endAt = now + v;
  else remainMs = v;
}

static void click() {
  uint32_t now = millis();
  if (ringing) return;  // le geste coupe déjà la sonnerie (timerService)
  if (running) {
    remainMs = remaining(now);
    running = false;
  } else if (remainMs) {
    endAt = now + remainMs;
    running = true;
  } else {
    remainMs = totalMs;  // à zéro : prêt pour un nouveau tour
  }
}

static void swipeX(int) {  // remise à la durée choisie
  running = false;
  remainMs = totalMs;
}

extern const PageOps chronoPage = {draw, wheel, click, swipeX};
