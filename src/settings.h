// Réglages persistants (NVS, via Preferences). Valeurs par défaut = constantes de config.h.
#pragma once
#include <stdint.h>
#include <string>
#include "pages/pages.h"

struct Settings {
  uint8_t encSteps;        // impulsions de l'encodeur par cran (1..4)
  uint16_t dimAfterS;      // atténuation de l'écran sans geste (s, 0 = jamais)
  uint16_t sleepAfterMin;  // extinction sans appareil connecté (min, 0 = jamais)
  uint8_t briDay, briNight;  // luminosité de l'écran (%)
  uint8_t briMode;         // 0 jour, 1 nuit, 2 auto (nuit entre nightFrom et nightTo, heure de l'iPhone)
  uint8_t nightFrom, nightTo;  // heures
  uint8_t notifMode;       // notifications iPhone : 0 aucune, 1 app + expéditeur, 2 app + expéditeur + texte
  uint8_t accent;          // accent de l'interface (index de ACCENT_RGB)
  uint8_t haptic;          // clic du buzzer à chaque cran et appui (0 = non)
  uint8_t pageOrder[PAGE_COUNT];  // ordre des pages au glissement vertical (Web UI) : chaque Page une fois
};
extern Settings settings;

enum : uint8_t { NOTIF_OFF, NOTIF_SENDER, NOTIF_FULL };
extern const uint32_t ACCENT_RGB[][2];  // préréglages d'accent : début et fin du dégradé (RGB 8 bits)
extern const char* const ACCENT_NAMES[];
extern const int ACCENT_COUNT;
// Choix des réglages à liste : page Réglages, Web UI (envoyés par /config) ; un import n'accepte que ceux-là.
static const uint16_t DIM_OPTS[] = {0, 10, 20, 30, 60, 120};   // s
static const uint16_t SLEEP_OPTS[] = {0, 5, 10, 20, 30, 60};   // min
static const uint8_t BRI_DAY_OPTS[] = {10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
static const uint8_t BRI_NIGHT_OPTS[] = {5, 10, 15, 20, 30, 40, 50};

void settingsLoad();
void settingsSave();
void settingsSelfTest();
// Ordre des pages : "024135" (un chiffre par Page, chacune une fois). false si la chaîne n'en est pas un.
bool pageOrderParse(const std::string& s, uint8_t* order);
std::string pageOrderText(const uint8_t* order);
bool settingsNight();         // luminosité de nuit en ce moment
uint8_t settingsBacklight();  // luminosité de base de l'écran, 0..255 (jour ou nuit)

// Scènes (page Scenes, réglées dans la Web UI) : LED et phares en un appui. Nom vide = scène non utilisée.
#define SCENE_COUNT 4  // aussi dans la Web UI (webui_page.h)
#define SCENE_NAME_MAX 16
enum : uint8_t { SCENE_LED_KEEP, SCENE_LED_OFF, SCENE_LED_ON };
struct Scene {
  char name[SCENE_NAME_MAX + 1];
  uint8_t led;               // SCENE_LED_*
  uint8_t color;             // préréglage (LED_COLORS) si !custom
  uint16_t hue;              // 0..359 si custom
  uint8_t custom;            // 1 : teinte
  uint8_t bri;               // 5..100 %
  int8_t mode;               // mode des phares 0..LIGHT_MODES-1, -1 : inchangé
};
extern Scene scenes[SCENE_COUNT];
void scenesSave();
// Texte d'une scène pour la Web UI : "nom|led|couleur|teinte|teinte?|luminosité|phares". false si invalide.
std::string sceneText(const Scene& s);
bool sceneParse(const std::string& t, Scene& s);

// Dernier état des LED Govee (préréglage, teinte, luminosité).
struct LedState { uint8_t color; uint16_t hue; bool custom; uint8_t bri; };
LedState ledStateLoad();
void ledStateSave(const LedState& s);

// Partage de connexion pour la mise à jour OTA (choisi à la molette ou dans la Web UI). false si aucun.
bool wifiLoad(std::string& ssid, std::string& pass);
void wifiSave(const char* ssid, const char* pass);

// Appareils à oublier, choisis dans la Web UI (le Bluetooth y est arrêté) : oubliés au démarrage suivant.
void bondForgetLater(const std::string& id);  // id = "adresse/type"
std::string bondForgetTake();                 // liste "id,id," puis effacée

// Nom des appareils appairés (NimBLE ne garde que leur adresse) : mémorisé à la connexion.
void bondNameSave(const std::string& addr, const std::string& name);
std::string bondName(const std::string& addr);  // "" si inconnu
