// Rendu : l'UI est composée dans un sprite 240x240, puis recopiée (décalée pendant un changement de page) bande par
// bande dans 2 petits buffers envoyés en DMA. Tous les buffers sont en SRAM interne : la StampS3 n'a pas de PSRAM.
#pragma once
#include <M5Dial.h>
#include <string>

extern M5Canvas canvas;
extern float frameShift;  // décalage vertical de l'image (glissement de page), appliqué à l'envoi

void displayInit();  // à appeler AVANT le BLE (blocs contigus en SRAM DMA)
void pushFrame();
void displayLowMem();  // libère les bandes DMA (session Wi-Fi), pushFrame continue sans
String mmss(float sec);
// Demi-largeur disponible (px) pour une ligne de texte de hauteur h centrée en y, à l'intérieur d'un cercle de
// rayon r centré sur l'écran (le bord le plus serré de la ligne compte).
int textSpace(int y, int h, int r);
