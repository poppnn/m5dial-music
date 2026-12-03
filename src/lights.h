// Phares (firmware "iPhone + phares", TARGET_HEADLIGHTS) : le M5Dial est client BLE du relais ESP32-C3 + CC1101
// (dossier headlights/), qui émet le mode choisi comme la télécommande d'origine des ampoules.
#pragma once
#include <string>

#define LIGHT_MODES 4

class NimBLEAdvertisedDevice;
bool lightsScanResult(const NimBLEAdvertisedDevice* d);  // appelé par le scan commun (govee.cpp) ; true = c'est le relais
void lightsService(bool lightsPage);  // connexion / reconnexion, à chaque tour de loop() ; ne scanne que sur la page
bool lightsConnected();
bool lightsBusy();                    // connexion en cours
std::string lightsName(int mode);     // nom donné dans la Web UI du relais ; "" = aucun fichier pour ce mode
bool lightsSend(int mode);            // false si non connecté ou mode vide
