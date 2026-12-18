#ifndef SPORT_LIPO_H
#define SPORT_LIPO_H

/*
 * sport_lipo.h  –  RC_Common (Rolle "S.Port" auf einem Zusatz-UART, siehe
 * uart_roles.h; urspruenglich aus ESP32-RC-Sound v7)
 *
 * S.Port Master-Polling (seit 1.9.0 wie ein FrSky-Empfaenger: alle
 * antwortenden IDs, bis zu 6 FLVSS/MLVSS, GPS, Vario, FAS usw.).
 * Der ESP32 übernimmt die Rolle des S.Port-Masters und pollt die Sensoren
 * aktiv ueber einen Zusatz-UART (Pins siehe Projekt). Die Zellspannungen
 * gehen als CRSF-Telemetrie an den Empfaenger.
 *
 * Schaltung (Half-Duplex, S.Port ist invertierter UART 57600 Baud):
 *
 *   ESP32 UART TX ──[1N4148 Anode→Kathode]──┬── S.Port Signal (gelb)
 *   ESP32 UART RX ───────────────────────────┤
 *                                        [10 kΩ]
 *   ESP32 GND ───────────────────────────────┴──────── S.Port GND (schwarz)
 *
 *   Diode 1N4148: Anode an UART TX, Kathode Richtung Bus
 *   (schwarzer Ring zeigt WEG vom ESP32, Richtung S.Port Kabel)
 *   Widerstand 10 kΩ (4,7 kΩ geht auch) von der Signalleitung nach GND:
 *   NOTWENDIG. S.Port ist invertiert (Ruhepegel LOW), die Diode kann die
 *   Leitung nur nach HIGH ziehen. Ohne Widerstand haengt die Leitung
 *   zwischen den Telegrammen offen.
 *
 * Sensor Poll-IDs (Werkseinstellung, im Projekt per Lua/Web aenderbar,
 * Liste siehe sportPollOptions() in uart_roles.h):
 *   Sensor 1 (Pack 1): Physical ID 2 → Poll-Byte 0xA1 (FLVSS ab Werk)
 *   Sensor 2 (Pack 2): Physical ID 3 → Poll-Byte 0x22 (umprogrammieren)
 *
 * CRSF-Telemetrie: Frame 0x0E, Quelle sportSourceBase(Index) fuer Sensor 1
 * und +1 fuer Sensor 2 (Werkseinstellung 1+2). Mehrere Module mit LiPo-
 * Sensoren brauchen verschiedene Quellen (sportLipoUseSourceIndex()).
 *
 * ⚠ 12S Hinweis: Bei 2×6S in Reihe darf GND NUR am ersten Sensor
 *   angeschlossen werden. Am zweiten Sensor entsteht sonst ein Kurzschluss!
 */

#include <Arduino.h>

class CRSF;

// S.Port: 57600 Baud, 8N1, invertiert
#define SPORT_BAUD       57600

// ── Sensor-Konfiguration ──────────────────────────────────────────────
#define SPORT_MAX_CELLS    6     // FLVSS/MLVSS: max. 6S pro Sensor
// 1.9.0: bis zu 6 LiPo-Sensoren. Pack 1/2 = die zwei eingestellten IDs
// (Lua/Web "LiPo Sensor 1/2"), Pack 3-6 = jeder weitere FLVSS, der beim
// Bus-Scan Zellen sendet (eigene ID). Quelle = Basis + Pack-Index.
#define SPORT_NUM_SENSORS  6

// Physical Poll-Bytes kommen aus dem Projekt (sportLipoUsePollIds()).
// Standardwerte (Werkseinstellung): Sensor 1 0xA1 (ID 2), Sensor 2 0x22 (ID 3)

// ── Protokoll-Konstanten ──────────────────────────────────────────────
#define SPORT_START_BYTE   0x7E
#define SPORT_DATA_FRAME   0x10
#define SPORT_CELLS_ID     0x0300   // Data-ID FLVSS Einzelzellen (0x0300–0x030F)
#define SPORT_STUFF_BYTE   0x7D     // Byte-Stuffing Escape
#define SPORT_STUFF_MASK   0x20     // XOR-Maske nach Escape

// ── Timing ────────────────────────────────────────────────────────────
#define SPORT_POLL_MS      30       // Poll-Intervall pro Sensor (ms) – gibt Antwortzeit
#define SPORT_TIMEOUT_MS   2000     // Sensor offline nach dieser Zeit ohne Paket

// ── Diagnose ──────────────────────────────────────────────────────────
// SPORT_DEBUG_RAW = 1 : jede Sekunde RX-Byte-Zähler + Hexdump auf Serial,
// zusaetzlich [CELL]-, [S.Port LIVE]- und Sensor-Offline-Meldungen.
// Fuer Normalbetrieb auf 0. Zum Debuggen auf 1 setzen.
#define SPORT_DEBUG_RAW    0

// SPORT_DEBUG_PROBE = 1 : Diagnose-Sweep (deaktiviert, war fehlerhaft).
#define SPORT_DEBUG_PROBE  0
#define SPORT_PROBE_PHASE_MS 5000   // Dauer pro ID-Phase im Sweep (ms)

// ── Datenstruktur pro Sensor ──────────────────────────────────────────
struct LipoSensorData {
    float    cellVoltage[SPORT_MAX_CELLS];  // Einzelzellen in Volt
    uint8_t  cellCount;                     // Erkannte Zellanzahl (0 = offline)
    float    totalVoltage;                  // Summe aller Zellen in Volt
    float    minCell;                       // Niedrigste Einzelzelle in Volt
    unsigned long lastUpdateMs;             // Zeitstempel letztes gültiges Paket
    bool     online;                        // true = Sensor antwortet
    uint8_t  poll;                          // 1.9.0: Poll-Byte des Sensors (0 = Platz frei)
};

// ── Öffentliche Daten ─────────────────────────────────────────────────
extern LipoSensorData lipoSensor[SPORT_NUM_SENSORS];

// ── Öffentliche Funktionen ────────────────────────────────────────────
// Aufruf aus uartPortsBegin() (uart_ports.h) fuer den Port mit Rolle S.Port.
void    sportLipoInit(HardwareSerial* serial, uint8_t rxPin, uint8_t txPin, uint32_t baud);
// Zeiger auf die zwei Poll-IDs des Projekts (werden live gelesen, Aenderung
// im Web wirkt sofort). Ohne Aufruf gelten 0xA1/0x22.
void    sportLipoUsePollIds(const uint8_t* ids2);
// Zeiger auf den Index der Zellen-Quelle (0..7, sportSourceBase() in
// uart_roles.h), wird live gelesen. Ohne Aufruf: Quelle 1+2.
void    sportLipoUseSourceIndex(const uint8_t* index);
void    sportLipoUpdate();              // Non-blocking, in loop() aufrufen
bool    sportLipoIsActive();            // true = UART initialisiert (ein Port hat die Rolle S.Port)

float   sportGetTotalVoltage();         // Gesamtspannung beider Packs (V)
float   sportGetMinCell();              // Niedrigste Einzelzelle aller Packs (V)
uint8_t sportGetTotalCells();           // Gesamtzellanzahl beider Packs
uint8_t sportCalcSoC(float minCell);    // SoC aus min. Zellspannung (0–100%)
void    sportSendCellsTelemetry(CRSF& crsf, uint8_t sensorIdx); // CRSF Voltages senden

// ── Diagnose-Zaehler (immer aktiv, nicht nur bei SPORT_DEBUG_RAW) ──────
// Uebernommen aus ESP32-GPS-Telemetry: granulare Zaehler machen "geht
// nicht" auf der Debug-Seite direkt sichtbar (kommen ueberhaupt Bytes an?
// werden Polls beantwortet? passt die CRC?), statt nur online/offline.
uint32_t sportGetRawBytesRx();      // alle je empfangenen Bytes auf dem S.Port-Bus
uint32_t sportGetPollsSent();       // von uns gesendete Polls (0x7E + Poll-ID)
uint32_t sportGetValidFrames();     // CRC-gueltige DATA_FRAMEs aller Sensoren (seit 1.9.2, vorher nur Zellen)
uint32_t sportGetCrcErrors();       // CRC-Fehler in Sensor-Antworten
uint32_t sportGetNoResponseCount(); // Poll gesendet, aber keine/ungueltige Antwort (kein DATA_FRAME)
uint8_t  sportGetLastPollId();      // zuletzt gesehene Poll-ID (eigene oder fremde Antwort)

// ── Bus-Scan (RC_Common 1.8.4) ─────────────────────────────────────────
// Jeder 3. Poll fragt reihum alle 28 Physical IDs ab (wie ein FrSky-
// Empfaenger). Liefert {"polls":n,"ids":[{"id":2,"poll":"A1","age":ms,
// "frames":n,"d":[["0300",anzahl,"rohwert"],...]},...]} fuer die Web-Diagnose.
// Telemetrie unveraendert (nur Zellen der zwei LiPo-IDs).
String   sportScanJson();

// ── S.Port komplett (RC_Common 1.9.0) ─────────────────────────────────
// Der Master pollt jede ID, die beim Scan geantwortet hat, laufend (wie ein
// FrSky-Empfaenger) und wertet alle bekannten Data-IDs aus (sport_decode.h):
// Zellen jedes FLVSS, GPS, Vario, FAS (Strom/Spannung/Tank), Drehzahl,
// Temperatur T1/T2, Fahrtmesser.
// Telemetrie aller Werte, reihum hoechstens 2 CRSF-Frames je Aufruf
// (alle 100 ms aus uartPortsTelemetry()). GPS nur, wenn sportGpsFresh().
void     sportSendBusTelemetry(CRSF& crsf);
// true = S.Port-GPS liefert Position (Breite+Laenge juenger als 3 s). Dann
// hat das S.Port-GPS Vorrang vor einem NMEA-GPS (CRSF kennt nur ein GPS).
bool     sportGpsFresh();
// Erkannte Werte fuer die Web-Diagnose: {"gps":{...},"alt":..,...}
String   sportBusJson();
// 1.9.3: Poll-Byte des Packs i (0/1 = eingestellte IDs, 2-5 = automatisch
// erkannte FLVSS, 0 = Platz frei). Fuer die Pack-Listen der Web-Seiten:
// Pack 3-6 nur zeigen, wenn != 0; Anzeige "ID n" = sportPollToIndex()+1.
uint8_t  sportPackPoll(uint8_t i);
// CRSF-Quelle der S.Port-Temperaturen (T1, T2 in einem Frame)
#define  SPORT_TEMP_SOURCE  10

#endif // SPORT_LIPO_H
