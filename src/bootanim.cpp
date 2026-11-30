// Animation de démarrage : réception par le port USB (protocole texte + données par blocs de 4 Ko acquittés, pour
// ne jamais déborder le tampon de réception) et lecture directe des JPEG dans la flash projetée en mémoire.
//   -> "BOOTANIM INFO"      <- "BOOTANIM CAP <taille partition> <images>"
//   -> "BOOTANIM CLEAR"     <- "BOOTANIM OK"
//   -> "BOOTANIM WIFI <nom>\t<mot de passe>"  <- "BOOTANIM OK" : partage de connexion pour la mise à jour OTA
//   -> "BOOTANIM PUT <n>"   <- "BOOTANIM READY", puis n octets par blocs de 4096, chacun acquitté par
//                              "BOOTANIM ACK <reçus>" ; à la fin "BOOTANIM DONE <images>" ou "BOOTANIM ERR <raison>"
#include <Arduino.h>
#include <esp_partition.h>
#include "bootanim.h"
#include "app.h"
#include "display.h"
#include "settings.h"

#define HDR        12
#define ENTRY      12
#define CHUNK      4096   // = un secteur de flash
#define MIN_FRAME_MS 20
#define RX_TIMEOUT_MS 5000

static const esp_partition_t* part = nullptr;
static const uint8_t* anim = nullptr;  // partition projetée en mémoire : les JPEG sont lus sur place
static spi_flash_mmap_handle_t mapHandle;
static uint16_t frames = 0;
static uint32_t animMs = 0;

static uint32_t rd32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t* p) { return p[0] | p[1] << 8; }
static uint32_t frameMs(const uint8_t* e) { return max<uint32_t>(rd16(e + 8), MIN_FRAME_MS); }

bool bootAnimParse(const uint8_t* d, size_t n, uint16_t& count, uint32_t& totalMs) {
  if (n < HDR || memcmp(d, "M5BA", 4)) return false;
  count = rd16(d + 4);
  uint32_t total = rd32(d + 8), table = HDR + (uint32_t)count * ENTRY;
  if (!count || total > n || table > total) return false;
  totalMs = 0;
  for (int i = 0; i < count; i++) {
    const uint8_t* e = d + HDR + i * ENTRY;
    uint32_t off = rd32(e), len = rd32(e + 4);
    if (off < table || len < 4 || len > total || off > total - len) return false;
    totalMs += frameMs(e);
  }
  return true;
}

static void unmap() {
  if (anim) spi_flash_munmap(mapHandle);
  anim = nullptr;
  frames = 0;
}

void bootAnimInit() {
  unmap();
  if (!part) part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "bootanim");
  if (!part) return;  // ancienne table de partitions (mise à jour "firmware seul") : pas d'animation possible
  uint8_t h[HDR];
  if (esp_partition_read(part, 0, h, HDR) != ESP_OK || memcmp(h, "M5BA", 4)) return;
  uint32_t total = rd32(h + 8);
  const void* p;
  if (total < HDR || total > part->size || esp_partition_mmap(part, 0, total, SPI_FLASH_MMAP_DATA, &p, &mapHandle) != ESP_OK)
    return;
  anim = (const uint8_t*)p;
  uint16_t n;
  uint32_t ms;
  if (bootAnimParse(anim, total, n, ms)) { frames = n; animMs = ms; }
  else unmap();
}

bool bootAnimStatic() { return frames == 1; }

// Durée minimale d'affichage au démarrage (ms depuis la mise sous tension) : un tour de l'animation, de 2,5 à 5 s.
// Sans elle, le téléphone qui se reconnecte en moins d'une seconde la remplaçait avant qu'on la voie. 0 sans image.
uint32_t bootAnimSplashMs() { return frames ? constrain(animMs, 2500u, 5000u) : 0; }

bool bootAnimDraw(uint32_t now) {
  if (!frames) return false;
  uint32_t t = now % animMs;
  for (int i = 0; i < frames; i++) {
    const uint8_t* e = anim + HDR + i * ENTRY;
    if (t < frameMs(e) || i == frames - 1) { canvas.drawJpg(anim + rd32(e), rd32(e + 4), 0, 0); break; }
    t -= frameMs(e);
  }
  return true;
}

// ---------- écriture (USB ou Wi-Fi) : par secteurs de 4 Ko, l'en-tête (premier secteur) en tout dernier ----------
static uint8_t* buf = nullptr;    // secteur en cours ; buf + CHUNK = premier secteur (en-tête), gardé pour la fin
static uint32_t want = 0, got = 0, bufLen = 0, firstLen = 0;

static bool writeSector(uint32_t off, const uint8_t* d, uint32_t n) {
  return esp_partition_erase_range(part, off, CHUNK) == ESP_OK && esp_partition_write(part, off, d, n) == ESP_OK;
}

uint32_t bootAnimCapacity() { return part ? part->size : 0; }

bool bootAnimBegin(uint32_t total) {
  free(buf);
  buf = nullptr;
  if (!part || total < HDR || total > part->size || !(buf = (uint8_t*)malloc(2 * CHUNK))) return false;
  unmap();
  esp_partition_erase_range(part, 0, CHUNK);  // l'ancienne animation est invalidée tout de suite
  want = total;
  got = bufLen = firstLen = 0;
  return true;
}

bool bootAnimWrite(const uint8_t* d, size_t n) {
  if (!buf || got + n > want) return false;
  while (n) {
    size_t k = min<size_t>(n, CHUNK - bufLen);
    memcpy(buf + bufLen, d, k);
    bufLen += k;
    got += k;
    d += k;
    n -= k;
    if (bufLen < CHUNK && got < want) continue;
    uint32_t off = got - bufLen;
    if (!off) { memcpy(buf + CHUNK, buf, bufLen); firstLen = bufLen; }
    else if (!writeSector(off, buf, bufLen)) return false;
    bufLen = 0;
  }
  return true;
}

// Transfert complet : en-tête écrit, animation relue. Incomplet ou en erreur : rien n'est validé (pas d'en-tête).
bool bootAnimEnd() {
  bool ok = buf && got == want && writeSector(0, buf + CHUNK, firstLen);
  free(buf);
  buf = nullptr;
  bootAnimInit();
  dirty = true;
  return ok && frames;
}

void bootAnimClear() {
  if (!part) return;
  free(buf);
  buf = nullptr;
  unmap();
  esp_partition_erase_range(part, 0, CHUNK);
  dirty = true;
}

// ---------- réception par USB ----------
static bool receiving = false;
static uint32_t lastRx = 0;
static char line[128];  // assez pour WIFI : nom 32 + mot de passe 63
static uint8_t lineLen = 0;

static void endRx(const char* err) {
  receiving = false;
  bool ok = bootAnimEnd() && !err;
  if (err) Serial.printf("BOOTANIM ERR %s\n", err);
  else if (ok) Serial.printf("BOOTANIM DONE %u\n", frames);
  else Serial.println("BOOTANIM ERR format");
}

// "<nom>\t<mot de passe>" : nom de 1 à 32 octets, mot de passe de 0 (réseau ouvert) à 63 octets.
static bool wifiParse(const char* s, std::string& ssid, std::string& pass) {
  const char* tab = strchr(s, '\t');
  size_t n = tab ? tab - s : 0;
  if (!n || n > 32 || strlen(tab + 1) > 63) return false;
  ssid.assign(s, n);
  pass = tab + 1;
  return true;
}

static void command(const char* s) {
  if (strncmp(s, "BOOTANIM ", 9)) return;
  s += 9;
  std::string ssid, pass;
  if (!strcmp(s, "INFO")) {
    Serial.printf("BOOTANIM CAP %u %u\n", part ? (unsigned)part->size : 0u, frames);
  } else if (!strncmp(s, "WIFI ", 5)) {
    if (!wifiParse(s + 5, ssid, pass)) { Serial.println("BOOTANIM ERR wifi"); return; }
    wifiSave(ssid.c_str(), pass.c_str());
    Serial.println("BOOTANIM OK");
    dirty = true;
  } else if (!part) {
    Serial.println("BOOTANIM ERR nopart");  // reflasher l'image complète (nouvelle table de partitions)
  } else if (!strcmp(s, "CLEAR")) {
    bootAnimClear();
    Serial.println("BOOTANIM OK");
  } else if (!strncmp(s, "PUT ", 4)) {
    uint32_t n = strtoul(s + 4, nullptr, 10);
    if (n < HDR || n > part->size) { Serial.println("BOOTANIM ERR size"); return; }
    if (!bootAnimBegin(n)) { Serial.println("BOOTANIM ERR memory"); return; }
    lastRx = millis();
    receiving = true;
    Serial.println("BOOTANIM READY");
  }
}

void bootAnimService() {
  if (!receiving) {
    while (Serial.available()) {
      int c = Serial.read();
      if (c == '\n' || c == '\r') {
        if (lineLen) { line[lineLen] = 0; lineLen = 0; command(line); }
        if (receiving) return;  // la suite : données binaires
      } else if (lineLen < sizeof(line) - 1) {
        line[lineLen++] = c;
      }
    }
    return;
  }
  uint8_t tmp[512];
  while (got < want && Serial.available()) {  // chaque bloc de 4 Ko reçu est acquitté (le PC envoie le suivant)
    int n = Serial.read(tmp, min<uint32_t>(sizeof(tmp), min<uint32_t>(CHUNK - got % CHUNK, want - got)));
    if (n <= 0) break;
    lastRx = millis();
    if (!bootAnimWrite(tmp, n)) { endRx("flash"); return; }
    if (got % CHUNK == 0 && got < want) Serial.printf("BOOTANIM ACK %u\n", (unsigned)got);
  }
  if (got == want) endRx(nullptr);
  else if (millis() - lastRx > RX_TIMEOUT_MS) endRx("timeout");
}

void bootAnimSelfTest() {
  uint8_t d[HDR + ENTRY + 4] = {'M', '5', 'B', 'A', 1, 0, 0, 0, sizeof(d), 0, 0, 0,
                                HDR + ENTRY, 0, 0, 0, 4, 0, 0, 0, 100, 0, 0, 0, 0xFF, 0xD8, 0xFF, 0xD9};
  uint16_t n;
  uint32_t ms;
  assert(bootAnimParse(d, sizeof(d), n, ms) && n == 1 && ms == 100);
  d[16] = 5;  // image qui dépasse la fin
  assert(!bootAnimParse(d, sizeof(d), n, ms));
  std::string ssid, pass;  // partage de connexion : espaces gardés, mot de passe vide permis, sans tabulation refusé
  assert(wifiParse("iPhone de Bob\tmot de passe", ssid, pass) && ssid == "iPhone de Bob" && pass == "mot de passe");
  assert(wifiParse("Open\t", ssid, pass) && ssid == "Open" && pass.empty());
  assert(!wifiParse("iPhone", ssid, pass) && !wifiParse("\tpass", ssid, pass));
  assert(!wifiParse("123456789012345678901234567890123\tp", ssid, pass));  // nom de 33 octets
}
