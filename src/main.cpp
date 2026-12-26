/*
 * M5Dial -> télécommande multimédia BLE : iPhone via "Apple Media Service" (AMS, avec titre et
 * progression), Android et Windows via HID (touches multimédia). Plus LED Govee, phares, scènes, minuteur, page système.
 *
 * Modules : ble_phone (AMS + HID), govee (LED), display (rendu DMA),
 * power (rétroéclairage, extinction), anim (easing, glissements), pages/ (une page par fichier).
 * Ici : setup, boucle principale, gestes, changement de page et cadence d'images.
 *
 * iPhone : un appel entrant prend tout l'écran (appui = décrocher, appui long = refuser) ; une notification
 * s'affiche par-dessus la page (app + expéditeur ; texte ou rien : Réglages), appui, tap ou glissement = la fermer.
 *
 * Pages, swipe vertical pour passer de l'une à l'autre : Musique, Phares, LED, Scènes, Minuteur, Horloge, Système, Réglages (ordre
 * choisi dans la Web UI). Sans téléphone, l'écran de démarrage attend ; appui, tap ou glissement = ouvrir les pages
 * quand même (LED, minuteur...). Il revient quand le téléphone se déconnecte.
 *   Encodeur  gauche/droite : volume -/+ (LED : luminosité)
 *   Bouton central          : play/pause (LED : on/off, Minuteur : départ/pause) ; tap : idem, sauf Musique
 *   Bouton central 0,6 s    : LED : molette = luminosité <-> teinte
 *   Bouton central 2 s      : extinction (sur batterie)
 *   Swipe gauche / droite   : piste suivante / précédente (LED : couleur, Minuteur : remise à la durée)
 */
#include <M5Dial.h>
#include <algorithm>
#include <esp_ota_ops.h>
#include "ancs.h"
#include "gb.h"
#include "anim.h"
#include "app.h"
#include "ble_phone.h"
#include "config.h"
#include "display.h"
#include "encoder.h"
#include "govee.h"
#include "lights.h"
#include "ota.h"
#include "webui.h"
#include "power.h"
#include "clock.h"
#include "settings.h"
#include "text.h"
#include "ui.h"
#include "pages/pages.h"

volatile bool dirty = true;
uint32_t lastInput = 0, lastGesture = 0;
uint32_t frameNo = 0;
static uint8_t pagePos = 0;     // rang dans settings.pageOrder
static Page page = PAGE_MUSIC;  // = settings.pageOrder[pagePos]

// Retour « haptique » : le M5Dial n'a pas de vibreur, le buzzer bipe (Réglages > Click). Mêmes sons que le firmware
// d'usine (M5Dial-UserDemo, main/hal/hal.cpp) : molette 7000 Hz dans un sens, 6000 Hz dans l'autre, bouton 2000 Hz,
// 20 ms chacun, à pleine puissance.
void haptic(int dir) {
  if (settings.haptic) M5Dial.Speaker.tone(dir < 0 ? 7000 : dir > 0 ? 6000 : 2000, 20);
}

// Changement de page (design M5Dial Fluid) : la page part de 36 px en s'effaçant, puis la suivante monte de 44 px en
// apparaissant, avec un léger rebond. Le décalage est appliqué au moment de l'envoi (pushFrame), sans 2e tampon
// d'image ; l'effacement passe par uiAlpha (couleurs mêlées au fond). Les points de page s'affichent DOTS_MS.
static int pageDir = 0;  // -1 = le contenu part vers le haut, +1 vers le bas, 0 = aucun changement
static bool pageFlipped = false;
static uint32_t pageStart = 0, dotsUntil = 0;
static float pageAlpha = 1;

static void startPageSlide(int dir) {
  if (pageDir) return;
  pageDir = dir;
  pageFlipped = false;
  pageStart = millis();
  dotsUntil = pageStart + PAGE_OUT_MS + PAGE_IN_MS + DOTS_MS;
}

static float pageOffset(uint32_t now) {
  pageAlpha = 1;
  if (!pageDir) return 0;
  uint32_t t = now - pageStart;
  if (t < PAGE_OUT_MS) {  // part tout de suite (easeOut) : un départ lent (easeIn) se sentait comme un retard
    float e = easeOutCubic(t / (float)PAGE_OUT_MS);
    pageAlpha = 1 - e;
    return pageDir * 36.f * e;
  }
  if (!pageFlipped) {
    pageFlipped = true;
    if (bootShown) { bootShown = false; bootSkipped = true; }  // parti de l'écran d'attente : sans fondu
    pagePos = (pagePos + (pageDir < 0 ? 1 : PAGE_COUNT - 1)) % PAGE_COUNT;  // vers le haut = page suivante
    page = (Page)settings.pageOrder[pagePos];
    goveeRetry = 0;  // cherche les LED tout de suite
  }
  if (t < PAGE_OUT_MS + PAGE_IN_MS) {
    float q = (t - PAGE_OUT_MS) / (float)PAGE_IN_MS;
    pageAlpha = easeOutCubic(std::min(1.f, q * 1.4f));
    return -pageDir * 44.f * (1.f - easeOutBackK(q, 1.1f));
  }
  pageDir = 0;
  return 0;
}

// Rend une frame. Retourne true tant qu'une animation est en cours (-> FPS élevé).
static bool draw(float dt) {
  frameNo++;
  uint32_t now = millis();
  updateSlide(now);
  musicTick(dt, now);  // l'arc, les titres et le volume suivent même hors de la page Musique
  updateFade(now);
  bool dimming = updateBacklight(now, dt);
  uiAlpha = 1;
  frameShift = pageOffset(now);  // avant de dessiner : la page bascule à mi-transition
  if (bootShown) {
    uiAlpha = pageAlpha;  // glissé vers une page : l'écran d'attente part comme une page
    uiBackground();
    drawBoot(now);
    pushFrame();
    return true;  // logo animé
  }
  std::string caller;
  if (ancsCall(caller)) {  // appel entrant : prioritaire sur toutes les pages
    frameShift = 0;
    drawCall(now, caller);
    pushFrame();
    return true;
  }
  // Carte de notification : la page dessous s'assombrit. Volume : seul l'anneau change (dessiné par-dessus).
  float va = PAGES[page]->wheel == volumeWheel ? volumeAlpha() : 0;
  float under = pageAlpha * (1 - 0.8f * toastScrim(now));
  uiAlpha = under;
  uiBackground();
  bool anim = PAGES[page]->draw(dt);
  float dots = std::min(1.f, std::max(0, (int32_t)(dotsUntil - now)) / 400.f);
  if (dots > 0) {
    uiAlpha = under * dots;
    uiPageDots(PAGE_COUNT, pagePos);
  }
  if (va > 0.01f) {
    uiAlpha = under;
    drawVolumeRing(va);
  }
  uiAlpha = 1;
  anim |= drawToast(now);
  pushFrame();
  return anim || dimming || fadeStart || slideDir || pageDir || dots > 0 || volumeAnimating();
}

// Garde anti-boucle : un firmware (mise à jour OTA) qui plante 3 fois de suite dans sa première minute (assert d'un
// auto-test, plantage au démarrage) rend la main à l'autre emplacement, qui garde le firmware d'avant. Le chargeur
// d'Arduino n'a pas de retour arrière. Emplacement vide ou invalide : refusé par esp_ota_set_boot_partition, on continue.
static RTC_NOINIT_ATTR uint32_t crashBoots;  // gardé au redémarrage logiciel ; à la mise sous tension : remis à 0

static void bootGuard() {
  esp_reset_reason_t r = esp_reset_reason();
  bool crash = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT;
  crashBoots = crash && crashBoots < 3 ? crashBoots + 1 : 0;
  if (crashBoots < 3) return;
  crashBoots = 0;
  const esp_partition_t* other = esp_ota_get_next_update_partition(nullptr);
  if (other && esp_ota_set_boot_partition(other) == ESP_OK) esp_restart();
}

void setup() {
  bootGuard();  // avant les auto-tests (assert)
  // Moins que les 240 MHz par défaut : le SPI de l'écran (APB 80 MHz) et le BLE ne changent pas. Fixé ici une fois
  // pour toutes : passer ensuite de 80 à 240 MHz pendant le fonctionnement plantait le M5Dial (écran noir).
  setCpuFrequencyMhz(CPU_MHZ);
  auto cfg = M5.config();
  M5Dial.begin(cfg, false, false);  // ni l'encodeur de la lib (lu par sondage : perdait des pas), ni RFID
  encoderInit();  // molette : compteur matériel PCNT
  M5Dial.BtnA.setHoldThresh(2000);
  Serial.begin(115200);
  settingsLoad();
  settingsSelfTest();
  page = (Page)settings.pageOrder[0];  // première page choisie dans la Web UI
  ancsSelfTest();
  gbSelfTest();
  cleanTextSelfTest();
  goveeSelfTest();
  otaSelfTest();
  webuiSelfTest();
  timerSelfTest();
  lightsSelfTest();
  sceneSelfTest();
  assert(stamp(0) == 1 && stamp(1000) == 1000 && 1000 - stamp(1000) == 0);  // jamais dans le futur
  { Spring s; for (int i = 0; i < 30; i++) s.step(1, 1 / 30.f, 900, 60); assert(fabsf(s.x - 1) < 0.01f); }  // 30 images/s : stable
  LedColor red = hueColor(0), green = hueColor(120), blue = hueColor(240);  // roue des teintes HSV
  assert(red.r == 255 && !red.g && !red.b && green.g == 255 && !green.r && blue.b == 255 && !blue.g);

  int st; float r, e;  // auto-tests : parseur AMS et repliement d'angle
  assert(parsePlaybackInfo("1,1.0,12.5", st, r, e) && st == 1 && e == 12.5f);
  assert(fabsf(wrap180(350.f) + 10.f) < 1e-3f && fabsf(wrap180(-190.f) - 170.f) < 1e-3f);
  assert(fabsf(easeOutBackK(0, 1.7f)) < 1e-4f && fabsf(easeOutBackK(1, 1.7f) - 1) < 1e-4f && easeOutBackK(0.7f, 1.7f) > 1);  // rebond

  M5Dial.Speaker.setVolume(255);  // pleine puissance, comme le firmware d'usine
  displayInit();  // buffers d'affichage AVANT le BLE : blocs contigus en SRAM interne
  uiInit();       // polices Manrope (tables de glyphes en RAM, images en flash)
  startBle();
  goveeInit();
  lastInput = millis();
}

void loop() {
  if (crashBoots && millis() > 60000) crashBoots = 0;  // une minute sans plantage : ce firmware tient
  M5Dial.update();
  if (needSetup) lastInput = millis();  // téléphone connecté : écran rallumé (il était atténué pendant l'attente) avant l'animation de validation
  startSetup();  // téléphone connecté et chiffré : découverte GATT en tâche de fond
  static Link prevLink = LINK_NONE;
  if (linkMode == LINK_NONE && prevLink != LINK_NONE) { ancsReset(); bootSkipped = false; }  // retour à l'attente
  prevLink = linkMode;
  gbService();  // Android / Windows : lignes reçues de Gadgetbridge ou du programme PC
  if (ancsService()) { lastInput = millis(); dirty = true; }  // appel ou notification : écran rallumé
  clockService();  // heure reçue de l'iPhone : appliquée ici (I2C du RTC hors de la tâche BLE)
  sceneService(millis());  // scène en cours : la barre LED, puis le relais, comme si leur page était ouverte
  timerService(millis());
  goveeService(page == PAGE_LED || sceneWants() == 1);
  lightsService(page == PAGE_LIGHTS || sceneWants() == 2);

  // Minuteur qui sonne : le geste qui le coupe ne fait rien d'autre (ni pause, ni LED, ni mode de phares envoyé),
  // jusqu'au relâcher ; molette : encore 500 ms. Un appel garde ses gestes.
  static uint32_t quietAt = 0;
  bool ring = timerRinging();
  if (ring) quietAt = stamp(millis());
  // Encodeur (accumule les impulsions jusqu'à un cran complet)
  int detents = encoderDetents(settings.encSteps);
  std::string caller;
  bool call = !bootShown && ancsCall(caller);
  bool quiet = quietAt && millis() - quietAt < 500;
  if (!quiet) quietAt = 0;
  if (!bootShown && !call && !quiet && detents) { PAGES[page]->wheel(detents); haptic(detents); }  // démarrage, appel : molette ignorée
  if (detents) dirty = true;  // image tout de suite : sinon jusqu'à 250 ms d'attente au repos
  if (volPing) { volPing = false; musicVolumePing(); dirty = true; }

  auto t = M5Dial.Touch.getDetail();
  uint32_t now = millis();
  if (detents || M5Dial.BtnA.isPressed() || t.isPressed()) lastInput = lastGesture = now;  // réveille l'écran atténué
  static bool swallowTouch = false;
  if (ring && !call && t.isPressed()) swallowTouch = true;
  bool touching = t.isPressed();
  if (swallowTouch) t.state = m5::touch_state_t::none;
  if (!touching) swallowTouch = false;

  // Aucun appareil connecté (ni geste) pendant settings.sleepAfterMin : extinction (0 = jamais)
  static uint32_t lastActive = 0;
  if (linkMode != LINK_NONE || lastInput == now || timerActive()) lastActive = now;  // minuteur : pas d'extinction
  if (settings.sleepAfterMin && now - lastActive > settings.sleepAfterMin * 60000UL) shutdown("Sleeping...");

  // Bouton déjà utilisé (refus d'appel, sonnerie coupée) : ignoré jusqu'à ce qu'il soit relâché, sinon le relâcher ferait un clic.
  static bool swallowBtn = false, longDone = false;  // longDone : appui long court déjà traité, pas de clic au relâcher
  if (ring && !call && M5Dial.BtnA.isPressed()) swallowBtn = true;
  bool btnClick = M5Dial.BtnA.wasClicked() && !swallowBtn && !longDone;
  bool btnHold = M5Dial.BtnA.wasHold() && !swallowBtn;
  if (M5Dial.BtnA.isReleased()) swallowBtn = longDone = false;
  if (!bootShown && !call && !longDone && !swallowBtn && PAGES[page]->longPress && M5Dial.BtnA.pressedFor(LONG_PRESS_MS)) {
    PAGES[page]->longPress();  // l'extinction reste possible en continuant d'appuyer jusqu'à 2 s
    haptic(0);
    longDone = true;
    dirty = true;
  }

  int ux = t.x, uy = t.y;
  // Écran de démarrage (aucun téléphone) : glissement vertical = page suivante / précédente directement ; appui, tap
  // ou glissement horizontal = ouvrir les pages (fondu)
  if (bootShown && !linkedAt && !fadeStart && !pageDir) {
    bool swipe = t.wasFlicked() || t.wasDragged();
    float dx = t.distanceX(), dy = t.distanceY();
    if (swipe && fabsf(dy) > fabsf(dx) && fabsf(dy) > SWIPE_MIN_PX) startPageSlide(dy < 0 ? -1 : +1);
    else if (btnClick || t.wasClicked() || swipe) bootSkipped = true;
    if (pageDir || bootSkipped) { haptic(0); dirty = true; }
    btnClick = false;
  }
  if (call) {  // appel entrant : rond vert / rouge, ou molette (appui = décrocher, appui long = refuser)
    int b = t.wasClicked() ? callButtonAt(ux, uy) : 0;
    if (b) { ancsAnswer(b > 0); dirty = true; }
    else if (!swallowBtn && M5Dial.BtnA.pressedFor(CALL_REJECT_MS)) { ancsAnswer(false); swallowBtn = true; dirty = true; }
    else if (btnClick) { ancsAnswer(true); dirty = true; }
    btnClick = btnHold = false;
  } else if (toastShown(now) && (btnClick || t.wasClicked())) {  // notification affichée : appui = la fermer
    ancsToastDismiss();
    btnClick = false;
    dirty = true;
  } else if (!bootShown && btnClick) {  // au relâcher, pour distinguer l'appui long
    PAGES[page]->click();
    haptic(0);
    dirty = true;
  } else if (!bootShown && t.wasClicked()) {
    bool acted = true;
    if (PAGES[page]->tap) acted = PAGES[page]->tap(ux, uy, t.getClickCount());
    else PAGES[page]->click();
    if (acted) haptic(0);
    dirty = true;
  }

  if (btnHold) shutdown("Power off...");  // appui long 2 s
  if (!bootShown && !call && (t.wasFlicked() || t.wasDragged())) {
    float dx = t.distanceX(), dy = t.distanceY();
    if (toastShown(now)) ancsToastDismiss();  // notification affichée : n'importe quel glissement la ferme
    else if (fabsf(dy) > fabsf(dx) && fabsf(dy) > SWIPE_MIN_PX) startPageSlide(dy < 0 ? -1 : +1);  // vertical : page
    else if (fabsf(dx) > SWIPE_MIN_PX) PAGES[page]->swipeX(dx > 0 ? +1 : -1);
    dirty = true;
  }
  if (titleChanged) {  // piste changée depuis l'iPhone : le nouveau titre entre par la droite
    titleChanged = false;
    if (!slideDir && page == PAGE_MUSIC) startSlide(-1, true);  // ailleurs, c'est le mode ou la couleur qui glisserait
  }

  // ~60 FPS max pendant une animation, 4 Hz au repos (économie de batterie)
  static uint32_t lastDraw = 0, lastFrameUs = micros();
  static bool animating = true;
  if (dirty || millis() - lastDraw >= (animating ? 16u : 250u)) {
    // Plafonné : après 250 ms de repos, un pas de temps entier ferait sauter les animations lissées (~87 % d'un coup)
    float fdt = std::min((micros() - lastFrameUs) / 1e6f, 1 / 30.f);
    lastFrameUs = micros();
    dirty = false;
    lastDraw = millis();
    uint32_t t0 = micros();
    animating = draw(fdt);
    frameMsShown += ((micros() - t0) / 1000.f - frameMsShown) * 0.2f;
    static uint16_t frames = 0;
    static uint32_t fpsStart = 0;
    frames++;
    if (millis() - fpsStart >= 1000) { fpsShown = frames; frames = 0; fpsStart = millis(); }
  }
  // Rend la main à FreeRTOS : le cœur s'arrête (tâche idle) au lieu de tourner à vide. 10 ms au repos suffisent :
  // l'encodeur compte en matériel (PCNT) et le BLE vit dans sa propre tâche.
  delay(animating || dirty ? 1 : 10);
}
