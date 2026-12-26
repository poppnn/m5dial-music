// Lecture d'un fichier .sub du Flipper Zero (Sub-GHz) en une suite de durées à émettre : > 0 émetteur allumé, < 0
// éteint (µs). Formats pris : "Protocol: RAW" (RAW_Data, tel quel) et "Protocol: Princeton" (Key / Bit / TE, codes
// fixes des télécommandes 433 MHz bon marché, aussi décodés ainsi pour l'EV1527). Autre protocole : le refaire en
// "Read RAW" sur le Flipper.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

struct Sub {
  uint32_t freq = 0;        // Hz
  bool fsk = false;         // préréglage 2-FSK (sinon OOK / AM)
  float devKhz = 0;         // écart de fréquence du 2-FSK
  std::string protocol;
  std::vector<int32_t> t;   // durées (µs)
};

// Ce qui tient en RAM avec le Bluetooth et le Wi-Fi : le texte (60 Ko) et les durées (32 Ko, 48 pendant que la liste
// grandit). Une capture RAW d'environ 2 s ; une télécommande répète son code bien plus vite.
#define SUB_MAX_PULSES 8192
#define SUB_MAX_BYTES  60000

// Bandes du CC1101 (MHz) : 300-348, 387-464, 779-928.
inline bool subFreqOk(uint32_t f) {
  return (f >= 300000000 && f <= 348000000) || (f >= 387000000 && f <= 464000000) || (f >= 779000000 && f <= 928000000);
}

// Valeur après "Nom: " sur sa ligne, ou nullptr.
inline const char* subField(const char* s, const char* name) {
  size_t n = strlen(name);
  for (const char* p = s; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : nullptr) {
    if (!strncmp(p, name, n) && p[n] == ':') return p + n + 1;
  }
  return nullptr;
}

// Princeton (PT2262 / EV1527) : bit 0 = TE haut, 3 TE bas ; bit 1 = 3 TE haut, TE bas ; puis TE haut et une pause
// de guard TE (Guard_time du fichier, 30 sinon). Répété 10 fois, comme le Flipper.
inline void subPrinceton(Sub& s, uint64_t key, int bits, int te, int guard) {
  for (int r = 0; r < 10; r++) {
    for (int i = bits - 1; i >= 0; i--) {
      bool one = key >> i & 1;
      s.t.push_back(one ? 3 * te : te);
      s.t.push_back(one ? -te : -3 * te);
    }
    s.t.push_back(te);
    s.t.push_back(-guard * te);
  }
}

// "" si le fichier est utilisable, sinon la raison (affichée dans la Web UI).
inline std::string subParse(const char* txt, Sub& s) {
  s = Sub();
  const char* v = subField(txt, "Frequency");
  if (!v) return "no Frequency line (is it a Flipper .sub file?)";
  s.freq = strtoul(v, nullptr, 10);
  if (!subFreqOk(s.freq)) return "frequency out of the CC1101 bands";
  v = subField(txt, "Preset");
  if (v && strstr(v, "2FSK")) {
    s.fsk = true;
    s.devKhz = strstr(v, "Dev476") ? 47.6f : 2.38f;
  } else if (v && strstr(v, "Custom")) {
    return "custom preset not supported: capture it again with AM650";
  }
  v = subField(txt, "Protocol");
  if (!v) return "no Protocol line";
  while (*v == ' ') v++;
  s.protocol.assign(v, strcspn(v, "\r\n"));
  if (s.protocol == "RAW") {
    for (const char* p = txt; (p = strstr(p, "RAW_Data:")); ) {
      char* e;
      for (p += 9;; p = e) {
        long d = strtol(p, &e, 10);
        if (e == p) break;
        if (d == 0 || labs(d) > 1000000) return "bad RAW_Data value";
        if (s.t.size() >= SUB_MAX_PULSES) return "RAW capture too long: record about 2 seconds";
        s.t.push_back((int32_t)d);
      }
    }
    if (s.t.empty()) return "no RAW_Data";
  } else if (s.protocol == "Princeton") {
    const char* k = subField(txt, "Key");
    const char* b = subField(txt, "Bit");
    const char* te = subField(txt, "TE");
    const char* g = subField(txt, "Guard_time");
    if (!k || !b) return "Princeton file without Key or Bit";
    uint64_t key = 0;
    for (const char* p = k; *p && *p != '\n'; p++) {
      char c = *p;
      int h = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
      if (h >= 0) key = key << 4 | h;
    }
    int bits = atoi(b), t = te ? atoi(te) : 400, guard = g ? atoi(g) : 30;
    if (bits < 1 || bits > 64 || t < 50 || t > 5000 || guard < 4 || guard > 100) return "bad Bit, TE or Guard_time";
    subPrinceton(s, key, bits, t, guard);
  } else {
    return "protocol " + s.protocol + " not supported: capture it again with Read RAW";
  }
  return "";
}

inline void subSelfTest() {
  Sub s;
  bool ok = subParse("Filetype: Flipper SubGhz RAW File\nVersion: 1\nFrequency: 433920000\n"
                     "Preset: FuriHalSubGhzPresetOok650Async\nProtocol: RAW\nRAW_Data: 361 -68 1203\r\nRAW_Data: -400 50\n", s).empty();
  if (!ok || s.freq != 433920000 || s.fsk || s.t.size() != 5 || s.t[1] != -68 || s.t[4] != 50) abort();
  ok = subParse("Frequency: 433920000\nPreset: FuriHalSubGhzPresetOok650Async\nProtocol: Princeton\nBit: 24\n"
                "Key: 00 00 00 00 00 95 D5 D4\nTE: 400\n", s).empty();
  // 0x95D5D4 : premier bit 1 (3 TE haut), deuxième 0 (TE haut) ; 10 x (24 bits + synchro) x 2 durées
  if (!ok || s.t.size() != 10 * 25 * 2 || s.t[0] != 1200 || s.t[1] != -400 || s.t[2] != 400 || s.t[49] != -30 * 400) abort();
  ok = subParse("Frequency: 433920000\nProtocol: Princeton\nBit: 24\nKey: 00 00 00 00 00 C9 80 44\nTE: 299\nGuard_time: 33\n",
                s).empty();
  if (!ok || s.t[49] != -33 * 299 || s.t[0] != 897 || s.t[47] != -897) abort();  // fichier du Flipper ; 0x44 finit par 0
  if (subParse("Frequency: 433920000\nPreset: FuriHalSubGhzPreset2FSKDev476Async\nProtocol: Princeton\nBit: 24\nKey: 01\n", s) != "" ||
      !s.fsk || s.devKhz != 47.6f) abort();
  if (subParse("Frequency: 500000000\nProtocol: RAW\nRAW_Data: 1 -1\n", s).empty()) abort();  // hors bandes
  if (subParse("Frequency: 433920000\nProtocol: KeeLoq\n", s).empty()) abort();             // non pris
}
