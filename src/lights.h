// Phares (page Headlights, tous les firmwares) : le M5Dial est client BLE du relais ESP32-C3 + CC1101
// (dossier headlights/), qui émet le mode choisi comme la télécommande d'origine des ampoules.
#pragma once
#include <string>

#define LIGHT_MODES 8  // emplacements du relais (SLOTS) ; la page ne montre que ceux qui ont un fichier

class NimBLEAdvertisedDevice;
bool lightsScanResult(const NimBLEAdvertisedDevice* d);  // appelé par le scan commun (govee.cpp) ; true = c'est le relais
void lightsService(bool lightsPage);  // connexion / reconnexion, à chaque tour de loop() ; ne scanne que sur la page
bool lightsConnected();
bool lightsBusy();                    // connexion en cours
bool lightsWaiting();                 // page Phares ouverte, relais pas encore connecté
std::string lightsName(int mode);     // nom donné dans la Web UI du relais ; "" = aucun fichier pour ce mode
                                      // (gardés en mémoire : connus hors connexion, et dans la Web UI du M5Dial)
bool lightsSend(int mode);            // false si non connecté ou mode vide
int lightsSent();                     // dernier mode envoyé (gardé à l'extinction), -1 si aucun
void lightsSendLater(int mode);       // envoyé dès que le relais est connecté (scènes) ; -1 = annuler
bool lightsPending();                 // un envoi attend encore la connexion
void lightsSelfTest();                // comparaison des versions du relais
int lightsPendingResult();            // après : 1 reçu par le relais, 0 refusé (mode vide), -1 pas tenté
std::string lightsVersion();          // version du relais lue à la connexion, "" si pas encore connecté

// Mise à jour du relais : Réglages > Update télécharge ota/relay.bin dans la partition "bootanim" ; à la connexion
// suivante, si la version du relais est plus ancienne, l'image lui est envoyée en Bluetooth.
#include <esp_partition.h>
const esp_partition_t* lightsImagePart();
std::string lightsImageVersion();     // version de l'image gardée, "" si aucune
void lightsImageSave(uint32_t size, const std::string& ver);
float lightsUpdateProgress();         // 0..1 pendant l'envoi, -1 sinon
std::string lightsUpdateStatus();     // résultat du dernier envoi, "" si aucun récent (affiché 6 s)
