// leak_sensor.h - RC_Common: Leckagesensor an einem Zusatz-UART (seit 1.8.0)
//
// Rolle "Leck" (UROLE_LECK): der UART bleibt aus, seine Pins arbeiten als
// GPIO. Fuehler (z. B. Seeed Grove Water Sensor, Kammfuehler aus
// Streifenraster) an RX und GND, der +5V-Pin des Ports bleibt frei.
//   Versorgung 0 "Ohne VCC": interner Pull-up an RX (ca. 45 kOhm) nur
//                waehrend der Messung, Fuehler-VCC frei.
//   Versorgung 1 "TX als VCC": Fuehler-VCC an TX, TX liefert 3,3 V nur
//                waehrend der Messung (Grove: 1 MOhm Pull-up auf der Platine,
//                deutlich empfindlicher).
//   Versorgung 2 "Modul S8050" (seit 1.14.0): rotes "Water Level Sensor"-
//                Modul mit Transistor, Pins S/+/-: S an RX, + an TX, - an
//                GND. Wasser laesst S STEIGEN (trocken ca. 0 V, nass bis ca.
//                2,6 V). Nass ab LEAK_S8050_MV (100 mV, trocken misst das
//                Modul 0 mV), auf Pins ohne ADC1 nass = HIGH. Die Einstellung
//                "Schwelle" gilt hier nicht.
// Einmal pro Sekunde messen (50 ms bzw. 250 ms), danach liegen beide Pins
// auf LOW: der Fuehler ist spannungslos und korrodiert kaum.
// Entscheidung auf ADC1-Pins per Spannungsschwelle (nass = Spannung unter
// der Schwelle), auf anderen Pins und bei Schwelle "Digital" per
// Logikpegel (LOW = nass).
// Alarm nach alarmSec nassen Messungen in Folge, Ende nach ebenso vielen
// trockenen. Telemetrie: CRSF-Temperatur-Frame (0x0D), Quelle teleId,
// Wert 1 = Alarm (0 / 100), Wert 2 = Fuehler gerade nass (0 / 100).
//
// Seit 1.13.0 bis zu zwei Fuehler (LEAK_SLOTS), je Port mit Rolle Leck
// einer: Platz 0 = erster Port der Tabelle (Port/UART B), Platz 1 = zweiter
// (Port/UART C). Jeder Platz hat eigene Einstellungen, eigenen Zustand und
// eine eigene Telemetrie-ID (ab Werk 5 bzw. 6). Ohne Platz-Angabe gilt
// Platz 0, die Aufrufe von vor 1.13.0 bleiben gueltig.
//
// Fuer die Projekte (gleich in allen Modulen):
//   NVS     leakNvsLoad/leakNvsSave, Schluessel lkmode lksec lktid lkthr,
//           Platz 1: lk2mode lk2sec lk2tid lk2thr
//   Lua     leakLuaAdd(): 6 Felder id..id+5 (Versorgung, Alarm nach,
//           Telemetrie ID, Status, testen, Schwelle), je Platz einmal
//   Web     leakConfigJson/leakConfigApply (GET/POST der Einstellungen,
//           Schluessel leak_* bzw. leak2_*), leakStatusJson (Zustand
//           "leak" bzw. "leak2"), JavaScript rcLeak* in /rc_common.js
#ifndef RC_LEAK_SENSOR_H
#define RC_LEAK_SENSOR_H

#include <stdint.h>

struct LeakConfig {
    uint8_t mode;       // 0 ohne VCC, 1 TX als VCC, 2 Modul S8050 (1.14.0)
    uint8_t alarmSec;   // 1..30
    uint8_t teleId;     // 0..31, Quelle des Temperatur-Frames
    uint8_t thr;        // 0 digital, 1..5 = Schwelle 1,0/1,5/2,0/2,5/3,0 V
};
static constexpr LeakConfig LEAK_DEFAULT  = {0, 3, 5, 4};
static constexpr LeakConfig LEAK_DEFAULT2 = {0, 3, 6, 4};   // 1.13.0: Platz 1, andere Telemetrie-ID
static constexpr uint8_t LEAK_SLOTS = 2;                    // 1.13.0: Fuehler je Modul
static constexpr const char* LEAK_MODE_OPTIONS = "Ohne VCC;TX als VCC;Modul S8050";
static constexpr uint8_t LEAK_MODE_COUNT = 3;                // 1.14.0: Modul S8050
static constexpr int32_t LEAK_S8050_MV  = 100;               // 1.14.0: nass ab 0,1 V (trocken 0 mV, auf Hardware ermittelt)
static constexpr const char* LEAK_THR_OPTIONS  = "Digital;1,0 V;1,5 V;2,0 V;2,5 V;3,0 V";
static constexpr uint8_t LEAK_THR_COUNT  = 6;
static constexpr uint8_t LEAK_LUA_FIELDS = 6;
inline int32_t leakThrMilliVolts(uint8_t thr) { return (thr >= 1 && thr < LEAK_THR_COUNT) ? 500 + 500 * (int32_t)thr : 0; }
void leakSanitize(LeakConfig& c);

// Lua: Felder id..id+5 im Ordner parent, nur sichtbar, wenn selected()
// true liefert (der Port des Platzes hat die Rolle Leck). save() speichert
// die Einstellungen des Projekts (z. B. NVS), cfg bleibt gueltig.
// 1.13.0: slot = Platz 0/1; port = Buchstabe im Feldnamen ('B' ->
// "Leck B Versorgung", 'C' -> "Leck C ..."), 0 = Namen wie bisher.
struct LeakLuaHooks {
    LeakConfig* cfg;
    void (*save)();
    bool (*selected)();
};
class LuaMenu;
void leakLuaAdd(LuaMenu& m, uint8_t id, uint8_t parent, const LeakLuaHooks* hooks, uint8_t slot = 0, char port = 0);

// Zustand je Platz (auf dem Host: immer "aus")
bool     leakIsActive(uint8_t slot = 0);
bool     leakAnyActive();                    // 1.13.0: irgendein Platz laeuft
bool     leakWet(uint8_t slot = 0);          // letzte Messung nass
bool     leakAlarm(uint8_t slot = 0);        // Alarm (oder Test) aktiv
bool     leakTestActive(uint8_t slot = 0);
int32_t  leakMilliVolts(uint8_t slot = 0);   // -1 = kein ADC1-Pin
uint32_t leakAlarmCount(uint8_t slot = 0);
uint8_t  leakWetCount(uint8_t slot = 0);
void     leakTest(uint32_t ms, uint8_t slot = 0);   // Test-Alarm fuer ms (0 = aus)
const char* leakStateText(uint8_t slot = 0); // "trocken", "nass", "LECK-ALARM", "TEST-ALARM", "aus"

#ifdef ARDUINO
#include <Arduino.h>
#include <Preferences.h>
class CRSF;
// Projekt: Einstellungen (live gelesen) vor uartPortsBegin() setzen
void     leakUseConfig(const LeakConfig* cfg, uint8_t slot = 0);
// von uart_ports (slot = Index des Ports in der Tabelle)
void     leakInit(uint8_t rx, uint8_t tx, uint8_t slot = 0);
void     leakUpdate();                 // alle Plaetze
void     leakTelemetry(CRSF& crsf);    // alle Plaetze, je ein Frame pro Sekunde

void     leakNvsLoad(Preferences& p, LeakConfig& c, uint8_t slot = 0);
void     leakNvsSave(Preferences& p, const LeakConfig& c, uint8_t slot = 0);
// 1.13.0: Einstellungen fuer diesen Platz schon im NVS? (Platz 1 fehlt nach
// dem Update von einer Firmware mit nur einem Fuehler)
bool     leakNvsHasSlot(Preferences& p, uint8_t slot);
// "leak_mode":0,"leak_sec":3,"leak_tid":5,"leak_thr":4 (ohne Komma davor/danach),
// Platz 1: "leak2_mode":... usw.
String   leakConfigJson(const LeakConfig& c, uint8_t slot = 0);
// Traegt leak_mode/leak_sec/leak_tid/leak_thr ein, leak_test startet bzw.
// stoppt den Test-Alarm (Platz 1: leak2_*). true = Einstellungen geaendert.
bool     leakConfigApply(const String& body, LeakConfig& c, uint8_t slot = 0);
// "leak":{"state":..,"alarm":..,"wet":..,"mv":..,"wet_count":..,"alarms":..}
// (Platz 1: "leak2":{...}) oder "" wenn der Fuehler nicht laeuft
String   leakStatusJson(uint8_t slot = 0);
#endif

#endif
