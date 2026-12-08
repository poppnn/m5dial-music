// État partagé entre modules.
#pragma once
#include <stdint.h>

extern volatile bool dirty;  // une nouvelle image est demandée tout de suite (écrit aussi par la tâche BLE)
extern uint32_t lastInput;   // millis() du dernier geste (molette, bouton, toucher), ou d'un réveil de l'écran (appel...)
extern uint32_t lastGesture; // millis() du dernier vrai geste seulement (coupe la sonnerie du minuteur)
void haptic(int dir);
// Horodatage millis() jamais 0 (0 = "aucun"). PAS "t | 1" : pour t pair c'est t + 1, dans le futur, et "now - t"
// valait alors ~49 jours (page LED / Phares crue quittée, fondus sautés).
inline uint32_t stamp(uint32_t t) { return t ? t : 1; }        // bip du buzzer (Réglages > Click) : dir < 0 / > 0 = cran de molette, 0 = appui
