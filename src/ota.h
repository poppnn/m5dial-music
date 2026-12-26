// Mise à jour sans fil (OTA) : par le partage de connexion du téléphone, choisi et son mot de passe tapé à la molette
// (ou dans la Web UI), télécharge le firmware publié sur GitHub Pages pour cette plateforme s'il change.
#pragma once

#include <string>

// Session Wi-Fi (Update, Web UI) : Bluetooth arrêté (sa mémoire sert au Wi-Fi), partage de connexion choisi à la
// molette et rejoint. On en sort toujours par un redémarrage.
void wifiSession(const char* title);
// Écran d'état plein écran : titre, ligne, anneau de progression (0..1, < 0 = aucun), seconde ligne.
void show(const char* title, const std::string& line, float progress = -1, const std::string& line2 = "");
void otaSelfTest();  // saisie du mot de passe à la molette
void otaRun();  // Réglages > Update : prend tout l'écran, ne revient pas (redémarre à la fin, même en cas d'échec)
// Wi-Fi déjà connecté (Update, Web UI) : attend qu'Internet réponde, lit la version publiée. "" = ok (ver rempli),
// sinon la raison de l'échec.
std::string otaLatest(std::string& ver);
bool otaRelayNew();  // le firmware publié du relais phares n'est pas encore dans le M5Dial
// Télécharge et installe cette version (si c'est la sienne : seulement le firmware du relais, s'il est nouveau), puis
// redémarre (ne revient pas). hook : appelé en continu (Web UI).
[[noreturn]] void otaInstall(const std::string& version, void (*hook)() = nullptr);
std::string otaStatusJson();  // ce que montre l'écran : {"title","line","line2","progress"}
