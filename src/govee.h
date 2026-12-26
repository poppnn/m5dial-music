// LED Govee H7090 : le M5Dial est client BLE de la barre LED (protocole Govee non officiel).
#pragma once
#include <initializer_list>
#include <stdint.h>

class NimBLEClient;
bool bleClosed(const NimBLEClient* c);   // connexion vraiment finie : isConnected() devient faux dès la demande
void bleDisconnect(NimBLEClient* c);     // ferme et attend la fin (tâche de fond seulement, 5 s au plus)

struct LedColor { const char* name; uint8_t r, g, b; };
extern const LedColor LED_COLORS[];
extern const int LED_COLOR_COUNT;

extern bool ledOn;    // état supposé : la barre ne renvoie pas son état
extern int ledColor;  // préréglage choisi (utilisé si !ledCustom)
extern int ledBri;    // 5..100 %
extern int ledHue;    // 0..359 : teinte continue
extern bool ledCustom;   // couleur courante = teinte ledHue (sinon le préréglage ledColor)
enum LedWheel { WHEEL_BRI, WHEEL_HUE, WHEEL_COUNT };
extern int ledWheel;     // ce que règle la molette de la page LED (appui long = suivant)
extern uint32_t goveeRetry;

void goveeInit();                  // callbacks du scan + dernier état mémorisé (après startBle)
void goveeSelfTest();              // courbe de luminosité
void goveeService(bool ledPage);   // connexion, envois limités en fréquence, mémorisation, à chaque tour de loop()
bool goveeConnected();
bool goveeBusy();                  // connexion à la barre en cours (tâche de fond)
bool goveeWaiting();               // page LED ouverte, barre pas encore connectée
void goveeSend(std::initializer_list<uint8_t> payload);
void goveeColorChanged();          // couleur modifiée : envoyée au prochain goveeService()
void goveePower(bool on);          // allumer / éteindre la barre : envoyé dès qu'elle est connectée
bool goveeSettled();               // connectée et tout envoyé (scènes)
void goveeChanged();               // luminosité / état modifiés : mémorisés après 2 s sans changement
LedColor ledCurrent();             // couleur courante (préréglage ou teinte), avec son nom
LedColor hueColor(int hue);        // teinte HSV à saturation et valeur maximales
