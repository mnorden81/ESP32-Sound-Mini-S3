// wifi_failsafe.h - RC_Common: WLAN-Auto-Failsafe
//
// Schaltet den Access Point ein, wenn laenger als die eingestellte Zeit kein
// gueltiges RC-Signal anliegt (z. B. Modell auf der Werkbank, Sender aus).
// Schaltet NIE automatisch wieder aus, sonst bricht eine laufende
// Konfiguration oder ein OTA-Update ab, sobald kurz wieder Signal kommt.
// Mit "WLAN dauerhaft an" laeuft der AP schon seit dem Booten.
//
// Reine Logik ohne Arduino-Abhaengigkeit (Host-Tests in tests/).
#ifndef RC_WIFI_FAILSAFE_H
#define RC_WIFI_FAILSAFE_H

#include <stdint.h>

class WifiFailsafe {
public:
    // Jeden Loop aufrufen. true = AP jetzt einschalten.
    bool check(unsigned long nowMs, bool alwaysOn, bool autoOn, uint16_t timeoutSec,
               bool busOk, bool apActive) {
        if (alwaysOn || busOk || !autoOn || apActive) { pending = false; return false; }
        if (!pending) { pending = true; sinceMs = nowMs; return false; }
        return nowMs - sinceMs >= (unsigned long)timeoutSec * 1000UL;
    }
private:
    unsigned long sinceMs = 0;
    bool          pending = false;
};

// WLAN-Jumper (seit 1.15.0): Steckbruecke bzw. Schalter gegen GND, z. B.
// GPIO13 auf den Ziege-One-Platinen. Meldet nur Aenderungen, und erst wenn
// der Pegel WIFI_JUMPER_STABLE_MS lang gleich war (Wackeln schaltet nichts).
// Gesteckt = WLAN an, abgezogen = die Einstellungen ("Dauerhaft an",
// Auto-WLAN) gelten wieder. Den Zustand beim Start wertet das Projekt
// selbst aus (begin()), danach loest erst eine Aenderung etwas aus.
static constexpr unsigned long WIFI_JUMPER_STABLE_MS = 500;
static constexpr uint8_t WJ_EV_NONE = 0;
static constexpr uint8_t WJ_EV_ON   = 1;   // Jumper gesteckt
static constexpr uint8_t WJ_EV_OFF  = 2;   // Jumper abgezogen
class WifiJumper {
public:
    void begin(bool on, unsigned long nowMs) { state = raw = on; sinceMs = nowMs; }
    // Jeden Loop aufrufen, on = Pin auf GND.
    uint8_t update(bool on, unsigned long nowMs) {
        if (on != raw) { raw = on; sinceMs = nowMs; return WJ_EV_NONE; }
        if (on == state || nowMs - sinceMs < WIFI_JUMPER_STABLE_MS) return WJ_EV_NONE;
        state = on;
        return on ? WJ_EV_ON : WJ_EV_OFF;
    }
    bool on() const { return state; }
private:
    bool          state   = false;
    bool          raw     = false;
    unsigned long sinceMs = 0;
};
#endif
