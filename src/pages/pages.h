// Pages de l'interface : chacune dessine dans `canvas` et réagit à la molette, à l'appui et au glissement
// horizontal. Le glissement vertical (changement de page) est géré par main.cpp.
#pragma once
#include <stdint.h>
#include <string>

// Numéros gardés dans les réglages (ordre des pages) : ne pas les renuméroter, ajouter à la fin.
enum Page : uint8_t {
  PAGE_MUSIC, PAGE_LED, PAGE_CHRONO, PAGE_CLOCK, PAGE_SYS, PAGE_SET,
  PAGE_LIGHTS,  // relais phares (ajoutée après les autres : numéros gardés)
  PAGE_SCENES,  // scènes : LED + phares en un appui (réglées dans la Web UI)
  PAGE_COUNT
};
extern const char* const PAGE_NAMES[PAGE_COUNT];  // noms affichés dans la Web UI

struct PageOps {
  bool (*draw)(float dt);      // true tant qu'une animation propre à la page est en cours
  void (*wheel)(int detents);  // crans de molette (signés)
  void (*click)();             // appui molette ou tap
  void (*swipeX)(int dir);     // +1 vers la droite, -1 vers la gauche
  // Tap écran à la position (x, y) de l'interface, n-ième tap rapproché. nullptr : comme click().
  // Renvoie true s'il a fait quelque chose (bip), false sinon (tap dans le vide : silence).
  bool (*tap)(int x, int y, uint8_t clicks);
  // Appui long court sur la molette (LONG_PRESS_MS, avant l'extinction à 2 s). nullptr : rien.
  void (*longPress)();
};
extern const PageOps* const PAGES[PAGE_COUNT];

void drawBoot(uint32_t now);                // écran de démarrage (aucun appareil connecté)
void musicTick(float dt, uint32_t now);     // à chaque image, quelle que soit la page (arc, titres)
void musicVolumePing();                     // le volume vient de changer : anneau de volume visible
void volumeWheel(int detents);              // molette = volume (pages Musique, Système)
float volumeAlpha();                        // voile du volume : 0 fermé .. 1 ouvert (ressort)
bool volumeAnimating();
void drawVolumeRing(float alpha);           // anneau extérieur = volume, en fondu par-dessus la page

// Écrans iPhone (notify.cpp) : appel entrant plein écran, notification en surimpression.
bool drawCall(uint32_t now, const std::string& caller);
int callButtonAt(int x, int y);  // tap pendant un appel : +1 décrocher, -1 refuser, 0 ailleurs
bool drawToast(uint32_t now);
float toastScrim(uint32_t now);  // 0..1 : la page sous la carte de notification est assombrie d'autant
bool toastShown(uint32_t now);

void timerService(uint32_t now);  // minuteur (page PAGE_CHRONO) : fin du compte, sonnerie, sur toutes les pages
void timerSelfTest();
bool timerRinging();
bool timerActive();               // compte ou sonne : le M5Dial ne s'éteint pas seul
int sceneWants();                 // scène en cours d'envoi : 0 rien, 1 la barre LED, 2 le relais phares
void sceneService(uint32_t now);  // avance la scène en cours (LED d'abord, puis phares : une connexion à la fois)
void sceneSelfTest();

extern uint16_t fpsShown;  // page Système : images/s et temps de rendu, mesurés par main.cpp
extern float frameMsShown;
extern uint32_t frameNo;   // numéro de l'image en cours (main.cpp) : une page voit si une image s'est faite sans elle
