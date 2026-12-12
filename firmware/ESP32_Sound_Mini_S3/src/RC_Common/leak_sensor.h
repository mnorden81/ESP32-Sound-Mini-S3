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
// Einmal pro Sekunde messen (50 ms bzw. 250 ms), danach liegen beide Pins
// auf LOW: der Fuehler ist spannungslos und korrodiert kaum.
// Entscheidung auf ADC1-Pins per Spannungsschwelle (nass = Spannung unter
// der Schwelle), auf anderen Pins und bei Schwelle "Digital" per
// Logikpegel (LOW = nass).
// Alarm nach alarmSec nassen Messungen in Folge, Ende nach ebenso vielen
// trockenen. Telemetrie: CRSF-Temperatur-Frame (0x0D), Quelle teleId,
// Wert 1 = Alarm (0 / 100), Wert 2 = Fuehler gerade nass (0 / 100).
//
// Fuer die Projekte (gleich in allen Modulen):
//   NVS     leakNvsLoad/leakNvsSave, Schluessel lkmode lksec lktid lkthr
//   Lua     leakLuaAdd(): 6 Felder id..id+5 (Versorgung, Alarm nach,
//           Telemetrie ID, Status, testen, Schwelle)
//   Web     leakConfigJson/leakConfigApply (GET/POST der Einstellungen),
//           leakStatusJson (Zustand), JavaScript rcLeak* in /rc_common.js
#ifndef RC_LEAK_SENSOR_H
#define RC_LEAK_SENSOR_H

#include <stdint.h>

struct LeakConfig {
    uint8_t mode;       // 0 ohne VCC, 1 TX als VCC
    uint8_t alarmSec;   // 1..30
    uint8_t teleId;     // 0..31, Quelle des Temperatur-Frames
    uint8_t thr;        // 0 digital, 1..5 = Schwelle 1,0/1,5/2,0/2,5/3,0 V
};
static constexpr LeakConfig LEAK_DEFAULT = {0, 3, 5, 4};
static constexpr const char* LEAK_MODE_OPTIONS = "Ohne VCC;TX als VCC";
static constexpr const char* LEAK_THR_OPTIONS  = "Digital;1,0 V;1,5 V;2,0 V;2,5 V;3,0 V";
static constexpr uint8_t LEAK_THR_COUNT  = 6;
static constexpr uint8_t LEAK_LUA_FIELDS = 6;
inline int32_t leakThrMilliVolts(uint8_t thr) { return (thr >= 1 && thr < LEAK_THR_COUNT) ? 500 + 500 * (int32_t)thr : 0; }
void leakSanitize(LeakConfig& c);

// Lua: Felder id..id+5 im Ordner parent, nur sichtbar, wenn selected()
// true liefert (ein Port hat die Rolle Leck). save() speichert die
// Einstellungen des Projekts (z. B. NVS), cfg bleibt gueltig.
struct LeakLuaHooks {
    LeakConfig* cfg;
    void (*save)();
    bool (*selected)();
};
class LuaMenu;
void leakLuaAdd(LuaMenu& m, uint8_t id, uint8_t parent, const LeakLuaHooks* hooks);

// Zustand (auf dem Host: immer "aus")
bool     leakIsActive();
bool     leakWet();          // letzte Messung nass
bool     leakAlarm();        // Alarm (oder Test) aktiv
bool     leakTestActive();
int32_t  leakMilliVolts();   // -1 = kein ADC1-Pin
uint32_t leakAlarmCount();
uint8_t  leakWetCount();
void     leakTest(uint32_t ms);   // Test-Alarm fuer ms (0 = aus)
const char* leakStateText(); // "trocken", "nass", "LECK-ALARM", "TEST-ALARM", "aus"

#ifdef ARDUINO
#include <Arduino.h>
#include <Preferences.h>
class CRSF;
// Projekt: Einstellungen (live gelesen) vor uartPortsBegin() setzen
void     leakUseConfig(const LeakConfig* cfg);
// von uart_ports
void     leakInit(uint8_t rx, uint8_t tx);
void     leakUpdate();
void     leakTelemetry(CRSF& crsf);

void     leakNvsLoad(Preferences& p, LeakConfig& c);
void     leakNvsSave(Preferences& p, const LeakConfig& c);
// "leak_mode":0,"leak_sec":3,"leak_tid":5,"leak_thr":4 (ohne Komma davor/danach)
String   leakConfigJson(const LeakConfig& c);
// Traegt leak_mode/leak_sec/leak_tid/leak_thr ein, leak_test startet bzw.
// stoppt den Test-Alarm. true = Einstellungen geaendert (speichern).
bool     leakConfigApply(const String& body, LeakConfig& c);
// "leak":{"state":..,"alarm":..,"wet":..,"mv":..,"wet_count":..,"alarms":..}
// oder "" wenn der Sensor nicht laeuft (ohne Komma davor/danach)
String   leakStatusJson();
#endif

#endif
