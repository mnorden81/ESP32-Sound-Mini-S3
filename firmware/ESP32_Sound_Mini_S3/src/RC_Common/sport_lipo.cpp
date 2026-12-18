/*
 * sport_lipo.cpp  –  RC_Common (Rolle "S.Port", aus ESP32-RC-Sound v7)
 *
 * S.Port Master: ESP32 pollt FrSky FLVSS/MLVSS Sensoren und parst
 * Einzelzell-Spannungen. Automatische Erkennung der Zellanzahl (1–6S).
 *
 * S.Port Paketformat (Sensor → Master, nach Byte-Stuffing 8 Bytes):
 *   Byte 0: 0x10 (DATA_FRAME)
 *   Byte 1: Data-ID Low
 *   Byte 2: Data-ID High
 *   Byte 3–6: Payload (32 Bit, Little Endian)
 *   Byte 7: CRC
 *
 * CELLS-Payload (Data-ID 0x0300, 32 Bit):
 *   Bits  3:0  → Zell-Startindex (0 = Paar 1+2, 1 = Paar 3+4, 2 = Paar 5+6)
 *   Bits 14:4  → Spannung Zelle A in Einheiten von 5mV
 *   Bits 17:15 → Gesamtzellanzahl des Packs (1–6), nur in Paket mit Index 0 gültig
 *   Bits 28:18 → Spannung Zelle B in Einheiten von 5mV (0 wenn nicht vorhanden)
 *
 * Beispiel 4S-Pack, erstes Paket (Index 0):
 *   Zelle 1 = 3.810V → 762 × 5mV, Zelle 2 = 3.820V → 764 × 5mV, Count = 4
 *   value = (0) | (762 << 4) | (4 << 15) | (764 << 18)
 */

#ifdef ARDUINO   // nur Firmware, nicht in den Host-Tests
#include "sport_lipo.h"
#include "uart_roles.h"
#include "CRSF_ESP32/crsf_esp32.h"
#include "sport_decode.h"

// Poll-IDs: Werkseinstellung, oder die des Projekts (sportLipoUsePollIds())
static const uint8_t SPORT_DEFAULT_POLL_IDS[2] = {0xA1, 0x22};
static const uint8_t* sportPollIds = SPORT_DEFAULT_POLL_IDS;
void sportLipoUsePollIds(const uint8_t* ids2) { sportPollIds = ids2 ? ids2 : SPORT_DEFAULT_POLL_IDS; }

// Zellen-Quelle (RC_Common 1.6.0): Index des Projekts, ohne Aufruf 0 = Quelle 1+2
static const uint8_t SPORT_DEFAULT_SRC = 0;
static const uint8_t* sportSrcIndex = &SPORT_DEFAULT_SRC;
void sportLipoUseSourceIndex(const uint8_t* index) { sportSrcIndex = index ? index : &SPORT_DEFAULT_SRC; }

// Zugriff auf den CRSF-Instanz aus dem Hauptsketch

// ── Globale Sensor-Daten ──────────────────────────────────────────────
LipoSensorData lipoSensor[SPORT_NUM_SENSORS] = {};

// ── UART-Instanz ──────────────────────────────────────────────────────
// Der UART kommt vom Projekt (uartPortsBegin(), siehe uart_ports.h).
static HardwareSerial* sportSerialPtr = nullptr;

// ── State-Machine ─────────────────────────────────────────────────────
// S.Port Sequenz nach einem Poll (Half-Duplex, eigenes Echo sichtbar):
//
//  Master TX:   0x7E  0xA1          (Poll: Start + Physical-ID)
//  Bus Echo:    0x7E  0xA1          (eigenes Echo zurück)
//  Sensor TX:   0x7E  0x10  D0..D6  CRC   (Antwort: Start + DATA_FRAME + 7 Bytes)
//
// Zustaende:
//   WAIT_START  : warte auf 0x7E
//   WAIT_ECHO   : erstes 0x7E gesehen – naechstes Byte ist Physical-ID-Echo (ignorieren)
//   WAIT_FRAME  : Echo konsumiert – warte auf naechstes 0x7E (Sensor-Antwort)
//   WAIT_FTYPE  : 0x7E der Sensor-Antwort gesehen – naechstes Byte muss 0x10 sein
//   RECV_DATA   : sammle 7 Payload-Bytes + 1 CRC-Byte
//
enum SportRxState : uint8_t { WAIT_START, WAIT_ECHO, WAIT_FRAME, WAIT_FTYPE, RECV_DATA };
static SportRxState rxState   = WAIT_START;
static uint8_t      rxBuf[7]  = {};
static uint8_t      rxIdx     = 0;
static bool         rxStuffed = false;

// Welcher Sensor gerade auf Antwort wartet
static uint8_t      pollSensor   = 0;
static unsigned long lastPollMs  = 0;
static uint8_t      lastPollId   = 0;   // Poll-ID der zuletzt gesehenen Antwort

// ── Bus-Scan (RC_Common 1.8.4, Diagnose) ──────────────────────────────
// Jeder dritte Poll-Zeitschlitz fragt reihum eine der 28 Physical IDs ab,
// wie ein FrSky-Empfaenger. Fuer jede ID, die antwortet, merkt sich die
// Firmware die Data-IDs (bis SPORT_SCAN_MAX_DIDS) mit letztem Rohwert. Das
// zeigt die Weboberflaeche (sportScanJson()). Die Telemetrie aendert sich
// dadurch nicht: ausgewertet werden weiter nur die Zellen der zwei LiPo-IDs.
static constexpr uint8_t SPORT_SCAN_IDS      = 28;
static constexpr uint8_t SPORT_SCAN_MAX_DIDS = 8;
static constexpr uint8_t SPORT_SCAN_EVERY    = 3;   // jeder 3. Poll ist ein Scan-Poll
struct SportScanEntry {
    uint32_t      frames;                         // gueltige Antworten dieser ID
    unsigned long lastMs;                         // letzte gueltige Antwort (millis)
    uint8_t       nDids;                          // Anzahl gemerkter Data-IDs
    uint16_t      dids[SPORT_SCAN_MAX_DIDS];      // Data-IDs in Reihenfolge des Auftretens
    uint32_t      vals[SPORT_SCAN_MAX_DIDS];      // letzter Rohwert je Data-ID
    uint32_t      counts[SPORT_SCAN_MAX_DIDS];    // Anzahl je Data-ID
};
static SportScanEntry sportScan[SPORT_SCAN_IDS] = {};
static uint8_t  sportScanNext  = 0;   // naechste zu scannende ID (Index 0..27)
static uint8_t  sportSlot      = 0;   // Zaehler der Poll-Zeitschlitze
static uint32_t g_sportScanPolls = 0;
static uint8_t  sportRrNext    = 27;  // 1.9.0: zuletzt normal gepollter Index
static unsigned long sportNow;   // gemeinsame Zeitbasis, siehe unten

static void sportScanRecord(uint8_t poll, uint16_t dataId, uint32_t val) {
    uint8_t idx = sportPollToIndex(poll);
    if (idx >= SPORT_SCAN_IDS || sportPollFromIndex(idx) != poll) return;   // unbekanntes Byte
    SportScanEntry& e = sportScan[idx];
    e.frames++;
    e.lastMs = sportNow;
    for (uint8_t i = 0; i < e.nDids; i++) {
        if (e.dids[i] == dataId) { e.vals[i] = val; e.counts[i]++; return; }
    }
    if (e.nDids < SPORT_SCAN_MAX_DIDS) {
        e.dids[e.nDids] = dataId; e.vals[e.nDids] = val; e.counts[e.nDids] = 1; e.nDids++;
    }
}

// ── Diagnose-Zaehler (immer aktiv) ─────────────────────────────────────
// Learning aus ESP32-GPS-Telemetry: diese vier Zaehler grenzen "geht
// nicht" sofort ein: 0 Rohbytes -> Verkabelung; Polls gesendet aber immer
// noResponse -> Physical-ID/Sensor nicht angeschlossen; crcErrors hoch ->
// Baudrate/Stoerung; validFrames steigt -> alles ok.
static uint32_t g_sportRawBytesRx      = 0;
static uint32_t g_sportPollsSent       = 0;
static uint32_t g_sportValidFrames     = 0;
static uint32_t g_sportCrcErrors       = 0;
static uint32_t g_sportNoResponseCount = 0;

// Gemeinsame Zeitbasis: wird am Anfang von sportLipoUpdate() gesetzt und in
// sportProcessByte() fuer lastUpdateMs genutzt. So rechnet der Timeout-Check
// mit exakt demselben Zeitstempel -> kein vorzeichenloser Unterlauf moeglich.
// sportNow ist oben beim Bus-Scan definiert (Startwert 0).

#if SPORT_DEBUG_PROBE
// Globale Zähler für den Diagnose-Sweep (werden in sportProcessByte erhöht)
uint32_t g_probeResp   = 0;
uint8_t  g_probeCells2 = 0;
uint8_t  g_probeCells3 = 0;
#endif

// ── S.Port komplett (1.9.0): erkannte Werte ───────────────────────────
// Je Art (sport_decode.h) letzter Rohwert + Zeitstempel. GPS-Breite und
// -Laenge kommen beide mit Data-ID 0x0800 (Bit 31 unterscheidet).
static constexpr unsigned long SPORT_VALUE_MAX_AGE = 3000;
struct SportBusValue { uint32_t raw; unsigned long ms; };
static SportBusValue sportBus[SK_COUNT] = {};
static SportBusValue sportLat = {}, sportLon = {};

static bool sportFresh(const SportBusValue& v, unsigned long now) {
    return v.ms != 0 && (now - v.ms) <= SPORT_VALUE_MAX_AGE;
}

// 1.9.1: GPS-Sensoren (ArduPilot/PX4/iNav, auch der "GPS-Koordinator")
// senden die Satellitenzahl als T2 (0x0410): Wert = Satelliten*10 + Fix.
// T2 von der ID, die auch GPS sendet (ab Werk 0x83 = FrSky-GPS-ID), ist
// deshalb die Satellitenzahl und keine Temperatur.
static uint8_t       sportGpsPoll = 0x83;
static SportBusValue sportSats = {};

static void sportBusRecord(uint16_t dataId, uint32_t val, uint8_t poll) {
    SportKind k = sportKind(dataId);
    if (k == SK_NONE || k == SK_CELLS) return;
    unsigned long t = sportNow ? sportNow : 1;   // 0 heisst "nie"
    if (k >= SK_GPS_LATLON && k <= SK_GPS_COURSE) sportGpsPoll = poll;
    if (k == SK_T2 && poll == sportGpsPoll) { sportSats.raw = val; sportSats.ms = t; return; }
    if (k == SK_GPS_LATLON) {
        SportBusValue& v = sportGpsIsLon(val) ? sportLon : sportLat;
        v.raw = val; v.ms = t;
    }
    sportBus[k].raw = val;
    sportBus[k].ms  = t;
}

// Pack-Platz fuer eine Poll-ID: 0/1 = eingestellte IDs, sonst ein freier
// Platz ab 2 (bleibt der ID bis zum Neustart, damit die Quelle stabil ist).
static int8_t sportPackSlot(uint8_t poll) {
    if (poll == sportPollIds[0]) { lipoSensor[0].poll = poll; return 0; }
    if (poll == sportPollIds[1] && sportPollIds[1] != sportPollIds[0]) { lipoSensor[1].poll = poll; return 1; }
    for (uint8_t i = 2; i < SPORT_NUM_SENSORS; i++)
        if (lipoSensor[i].poll == poll) return (int8_t)i;
    for (uint8_t i = 2; i < SPORT_NUM_SENSORS; i++)
        if (lipoSensor[i].poll == 0) { lipoSensor[i].poll = poll; return (int8_t)i; }
    return -1;   // mehr als 6 LiPo-Sensoren: Rest ignorieren
}

// ── CRC (S.Port: Summe aller Bytes mod 256, dann 0xFF minus Ergebnis) ─
static uint8_t sportCrc(const uint8_t* buf, uint8_t len) {
    uint16_t sum = 0;
    for (uint8_t i = 0; i < len; i++) sum += buf[i];
    sum = (sum >> 8) + (sum & 0xFF);
    return (uint8_t)(0xFF - sum);
}

// ── Empfangenes Byte verarbeiten ──────────────────────────────────────
static void sportProcessByte(uint8_t b) {

    // 0x7E ist immer Frame-Start
    if (b == SPORT_START_BYTE) {
        // Jedes 0x7E startet einen neuen Frame. Danach kommt die Poll-ID,
        // dann DIREKT das DATA_FRAME (0x10) + Daten – KEIN zweites 0x7E.
        rxState   = WAIT_ECHO;   // naechstes Byte = Poll-ID (Echo)
        rxIdx     = 0;
        rxStuffed = false;
        return;
    }

    switch (rxState) {

        case WAIT_ECHO:
            // Poll-ID (z.B. 0xA1 / 0x22). Merken, welcher Sensor antwortet,
            // dann direkt auf das DATA_FRAME-Byte warten.
            lastPollId = b;
            rxState    = WAIT_FTYPE;
            break;

        case WAIT_FTYPE:
            // Muss 0x10 (DATA_FRAME) sein. Alles andere (z.B. 0x00 = kein
            // Sensor / Leerantwort) verwerfen und auf naechstes 0x7E warten.
            if (b != SPORT_DATA_FRAME) {
                g_sportNoResponseCount++;
                rxState = WAIT_START;
                break;
            }
            rxState = RECV_DATA;
            rxIdx   = 0;
            break;

        case RECV_DATA:
            // Byte-Stuffing auflösen (nur in Nutzlast, nicht auf 0x7E)
            if (!rxStuffed && b == SPORT_STUFF_BYTE) {
                rxStuffed = true;
                break;
            }
            if (rxStuffed) {
                b ^= SPORT_STUFF_MASK;
                rxStuffed = false;
            }

            if (rxIdx < 7) rxBuf[rxIdx++] = b;

            if (rxIdx == 7) {
                rxState = WAIT_START;

                // rxBuf layout (DATA_FRAME bereits in WAIT_FTYPE konsumiert):
                //   [0..1] = Data-ID (LE)
                //   [2..5] = Payload (LE)
                //   [6]    = CRC
                // S.Port CRC: Summe aller Bytes nach 0x7E: 0x10 + DataID[0..1] + Payload[0..3]
                uint16_t crcSum = SPORT_DATA_FRAME;
                for (uint8_t i = 0; i < 6; i++) crcSum += rxBuf[i];
                crcSum = (crcSum >> 8) + (crcSum & 0xFF);
                uint8_t expectedCrc = (uint8_t)(0xFF - crcSum);
                if (expectedCrc != rxBuf[6]) { g_sportCrcErrors++; break; }

                // ── Data-ID (16 Bit, LE) ──────────────────────────────
                uint16_t dataId = (uint16_t)rxBuf[0] | ((uint16_t)rxBuf[1] << 8);

                // ── Payload (32 Bit, LE) ──────────────────────────────
                uint32_t val = (uint32_t)rxBuf[2]
                             | ((uint32_t)rxBuf[3] << 8)
                             | ((uint32_t)rxBuf[4] << 16)
                             | ((uint32_t)rxBuf[5] << 24);

                // 1.8.4: jede gueltige Antwort fuer den Bus-Scan merken
                sportScanRecord(lastPollId, dataId, val);
                // 1.9.0: alle bekannten Werte (GPS, Vario, FAS, ...) merken
                sportBusRecord(dataId, val, lastPollId);
                g_sportValidFrames++;   // 1.9.2: alle gueltigen Frames, nicht nur Zellen

                if (dataId < SPORT_CELLS_ID || dataId > (SPORT_CELLS_ID + 0x0F)) break;

                // ── CELLS dekodieren (FrSky FLVSS / pawelsky-Format) ───
                //   Bits  0-3  : firstCellNo (Index des ersten Zellpaars)
                //   Bits  4-7  : cellNum     (Gesamtzahl Zellen im Pack)
                //   Bits  8-19 : Zelle (firstCellNo)   * 500   (12 Bit)
                //   Bits 20-31 : Zelle (firstCellNo+1) * 500   (12 Bit)
                uint8_t firstCell  = (uint8_t)(val & 0x0F);
                uint8_t totalCells = (uint8_t)((val >> 4) & 0x0F);
                float   voltA      = ((val >> 8)  & 0xFFF) / 500.0f;
                float   voltB      = ((val >> 20) & 0xFFF) / 500.0f;

                // Leerantwort (cellNum==0) ignorieren – ist kein gueltiger Pack
                if (totalCells == 0 || totalCells > SPORT_MAX_CELLS) break;

                // ── Sensor anhand der Poll-ID zuordnen (1.9.0) ────────
                // Eingestellte IDs -> Pack 1/2, jede weitere ID mit Zellen
                // bekommt einen eigenen Pack (3-6) statt Pack 1/2 zu stoeren.
                int8_t slot = sportPackSlot(lastPollId);
                if (slot < 0) break;
                uint8_t sIdx = (uint8_t)slot;

#if SPORT_DEBUG_RAW
                Serial.printf("[CELL] pollID=0x%02X -> Sensor%d  cells=%d firstCell=%d  vA=%.3f vB=%.3f\n",
                              lastPollId, sIdx + 1, totalCells, firstCell, voltA, voltB);
#endif

                LipoSensorData& s = lipoSensor[sIdx];
                s.cellCount = totalCells;

                // Spannungen an die richtigen Positionen schreiben
                if (firstCell < SPORT_MAX_CELLS && voltA > 0.01f)
                    s.cellVoltage[firstCell] = voltA;
                if ((firstCell + 1) < SPORT_MAX_CELLS && voltB > 0.01f)
                    s.cellVoltage[firstCell + 1] = voltB;

                // Gesamt- und Minimalspannung neu berechnen (bekannte Zellen)
                s.totalVoltage = 0.0f;
                s.minCell      = 9.9f;
                for (uint8_t i = 0; i < s.cellCount; i++) {
                    s.totalVoltage += s.cellVoltage[i];
                    if (s.cellVoltage[i] > 0.1f && s.cellVoltage[i] < s.minCell)
                        s.minCell = s.cellVoltage[i];
                }
                if (s.minCell > 9.0f) s.minCell = 0.0f;
                // Gemeinsame Zeitbasis sportNow nutzen (vom Timeout-Check geteilt),
                // damit (now - lastUpdateMs) niemals vorzeichenlos unterlaeuft und
                // der Sensor nicht faelschlich sofort offline geht.
                s.lastUpdateMs = sportNow;
                s.online       = true;
            }
            break;

        default:
            rxState = WAIT_START;
            break;
    }
}

// ── Initialisierung ───────────────────────────────────────────────────
// serial/rxPin/txPin/baud kommen von uartPortsBegin() (uart_ports.h).
void sportLipoInit(HardwareSerial* serial, uint8_t rxPin, uint8_t txPin, uint32_t baud) {
    sportSerialPtr = serial;
    sportSerialPtr->begin(baud, SERIAL_8N1, rxPin, txPin, true);

    // Sensor-Strukturen zurücksetzen
    for (uint8_t i = 0; i < SPORT_NUM_SENSORS; i++) {
        memset(&lipoSensor[i], 0, sizeof(LipoSensorData));
    }
    memset(sportBus, 0, sizeof(sportBus));
    sportLat = {}; sportLon = {}; sportSats = {};

    rxState    = WAIT_START;
    pollSensor = 0;
    lastPollMs = 0;

    Serial.printf("[S.Port] Init: TX=GPIO%d  RX=GPIO%d  %u Baud (invertiert)\n",
                  txPin, rxPin, (unsigned)baud);
}

// isActive(): true, sobald sportLipoInit() gelaufen ist.
bool sportLipoIsActive() { return sportSerialPtr != nullptr; }

// ── Update (non-blocking, in loop() aufrufen) ─────────────────────────
void sportLipoUpdate() {
    // Schutz: ohne sportLipoInit() (kein Port mit Rolle S.Port) ist die UART nicht
    // initialisiert - ohne diesen Check gaebe es einen Null-Pointer-Zugriff.
    if (sportSerialPtr == nullptr) return;
    unsigned long now = millis();
    sportNow = now;   // gemeinsame Zeitbasis fuer sportProcessByte() (lastUpdateMs)

#if SPORT_DEBUG_RAW
    // Diagnose-Lebenszeichen: zaehlt Aufrufe pro Sekunde (nur im Debug-Build).
    static unsigned long lastAlive = 0;
    static uint32_t      callCount = 0;
    callCount++;
    if (now - lastAlive >= 1000) {
        lastAlive = now;
        bool ptrOk = (sportSerialPtr != nullptr);
        uint32_t avail = ptrOk ? (uint32_t)sportSerialPtr->available() : 0;
        Serial.printf("[S.Port LIVE] Updates/s=%lu  ptrOk=%d  avail=%lu\n",
                      (unsigned long)callCount, ptrOk, (unsigned long)avail);
        callCount = 0;
    }
#endif

#if SPORT_DEBUG_RAW
    static unsigned long lastDbg = 0;
    static uint32_t      rxByteCount = 0;
    static uint8_t       dbgLine[32];
    static uint8_t       dbgIdx = 0;
#endif

    // Empfangene Bytes verarbeiten
    while (sportSerialPtr->available()) {
        uint8_t bb = (uint8_t)sportSerialPtr->read();
        g_sportRawBytesRx++;
#if SPORT_DEBUG_RAW
        rxByteCount++;
        if (dbgIdx < sizeof(dbgLine)) dbgLine[dbgIdx++] = bb;
#endif
        sportProcessByte(bb);
    }

#if SPORT_DEBUG_RAW
    // Alle 1000 ms: Anzahl RX-Bytes + die letzten empfangenen Bytes als Hex ausgeben
    if (now - lastDbg >= 1000) {
        lastDbg = now;
        Serial.printf("[S.Port DBG] RX-Bytes/s: %lu  | letzte: ", (unsigned long)rxByteCount);
        for (uint8_t i = 0; i < dbgIdx; i++) Serial.printf("%02X ", dbgLine[i]);
        Serial.printf(" | Pack1.online=%d cells=%d\n",
                      lipoSensor[0].online, lipoSensor[0].cellCount);
        rxByteCount = 0;
        dbgIdx      = 0;
    }
#endif

    // Sensor-Timeout prüfen
    for (uint8_t i = 0; i < SPORT_NUM_SENSORS; i++) {
        if (lipoSensor[i].online &&
            (now - lipoSensor[i].lastUpdateMs) > SPORT_TIMEOUT_MS) {
            lipoSensor[i].online     = false;
            lipoSensor[i].cellCount  = 0;
            lipoSensor[i].totalVoltage = 0.0f;
            lipoSensor[i].minCell    = 0.0f;
            // poll bleibt: Pack behaelt Platz und Quelle
#if SPORT_DEBUG_RAW
            Serial.printf("[S.Port] Sensor %d offline\n", i + 1);
#endif
        }
    }

    // Anzahl aktiver (unterschiedlicher) Sensoren bestimmen:
    // Sind beide Poll-IDs identisch, ist nur Sensor 1 konfiguriert.
    uint8_t activeSensors = 1;
    if (sportPollIds[1] != sportPollIds[0]) {
        activeSensors = SPORT_NUM_SENSORS;
    }

    // Poll-Zyklus mit garantiertem Antwortfenster:
    //   1. Poll senden, dann SPORT_RESPONSE_MS auf Antwort warten
    //   2. erst danach den nächsten Sensor pollen
    // So wird die Antwort eines Sensors nie durch den nächsten Poll
    // abgeschnitten – das war die Ursache, warum 2 Sensoren gleichzeitig
    // nicht funktionierten (einzeln dagegen schon).
    if ((now - lastPollMs) >= SPORT_POLL_MS) {
        lastPollMs = now;

        uint8_t pollByte;
        if (++sportSlot >= SPORT_SCAN_EVERY) {
            // 1.8.4: Scan-Poll, reihum alle 28 Physical IDs
            sportSlot = 0;
            pollByte = sportPollFromIndex(sportScanNext);
            sportScanNext = (sportScanNext + 1) % SPORT_SCAN_IDS;
            g_sportScanPolls++;
        } else {
            // 1.9.0: reihum jede ID, die eingestellt ist oder in den letzten
            // 5 s geantwortet hat (wie ein FrSky-Empfaenger). So kommen
            // weitere LiPo-Sensoren, GPS usw. am selben Bus regelmaessig dran.
            pollByte = sportPollIds[0];
            for (uint8_t n = 1; n <= SPORT_SCAN_IDS; n++) {
                uint8_t idx = (uint8_t)((sportRrNext + n) % SPORT_SCAN_IDS);
                uint8_t pb  = sportPollFromIndex(idx);
                bool want = (pb == sportPollIds[0]) ||
                            (activeSensors > 1 && pb == sportPollIds[1]) ||
                            (sportScan[idx].frames && (now - sportScan[idx].lastMs) < 5000);
                if (want) { pollByte = pb; sportRrNext = idx; break; }
            }
        }

        // 0x7E + Physical-ID senden → Sensor antwortet mit DATA_FRAME
        sportSerialPtr->write(SPORT_START_BYTE);
        sportSerialPtr->write(pollByte);
        g_sportPollsSent++;

        // State-Machine für die erwartete Antwort vorbereiten
        rxState   = WAIT_START;
        rxIdx     = 0;
        rxStuffed = false;
    }
}

// ── Hilfsfunktionen ───────────────────────────────────────────────────

float sportGetTotalVoltage() {
    float v = 0.0f;
    for (uint8_t i = 0; i < SPORT_NUM_SENSORS; i++)
        if (lipoSensor[i].online) v += lipoSensor[i].totalVoltage;
    return v;
}

float sportGetMinCell() {
    float minV  = 9.9f;
    bool  found = false;
    for (uint8_t i = 0; i < SPORT_NUM_SENSORS; i++) {
        if (lipoSensor[i].online && lipoSensor[i].minCell > 0.1f) {
            if (lipoSensor[i].minCell < minV) { minV = lipoSensor[i].minCell; found = true; }
        }
    }
    return found ? minV : 0.0f;
}

uint8_t sportGetTotalCells() {
    uint8_t n = 0;
    for (uint8_t i = 0; i < SPORT_NUM_SENSORS; i++)
        if (lipoSensor[i].online) n += lipoSensor[i].cellCount;
    return n;
}

/*
 * Ladezustand (SoC) aus niedrigster Einzelzellspannung (LiPo-Ruhespannung):
 *   4.20V = 100%   4.00V = 75%   3.80V = 50%
 *   3.60V = 25%    3.40V = 10%   < 3.40V = 0%
 */
uint8_t sportCalcSoC(float minCell) {
    if (minCell <= 0.1f)  return 0;
    if (minCell >= 4.20f) return 100;
    if (minCell >= 4.00f) return (uint8_t)map((long)(minCell * 100), 400, 420,  75, 100);
    if (minCell >= 3.80f) return (uint8_t)map((long)(minCell * 100), 380, 400,  50,  75);
    if (minCell >= 3.60f) return (uint8_t)map((long)(minCell * 100), 360, 380,  25,  50);
    if (minCell >= 3.40f) return (uint8_t)map((long)(minCell * 100), 340, 360,  10,  25);
    return 0;
}

/*
 * Einzelzellen eines Sensors als CRSF Voltages-Telemetrie senden.
 * sensorIdx: 0 = Pack 1 (source_id=1), 1 = Pack 2 (source_id=2)
 * Werte in mV (int32_t). EdgeTX erkennt diese nach "Sensor suchen"
 * als native Sensoren und zeigt sie als Widgets an.
 */
void sportSendCellsTelemetry(CRSF& crsf, uint8_t sensorIdx) {
    if (sensorIdx >= SPORT_NUM_SENSORS) return;
    const LipoSensorData& s = lipoSensor[sensorIdx];
    if (!s.online || s.cellCount == 0) return;

    uint8_t srcId = sportSourceBase(*sportSrcIndex) + sensorIdx;

    int32_t mv[SPORT_MAX_CELLS];
    for (uint8_t i = 0; i < s.cellCount; i++)
        mv[i] = (int32_t)(s.cellVoltage[i] * 1000.0f + 0.5f);

    switch (s.cellCount) {
        case 1: crsf.send_tele_Voltages(srcId, {mv[0]}); break;
        case 2: crsf.send_tele_Voltages(srcId, {mv[0], mv[1]}); break;
        case 3: crsf.send_tele_Voltages(srcId, {mv[0], mv[1], mv[2]}); break;
        case 4: crsf.send_tele_Voltages(srcId, {mv[0], mv[1], mv[2], mv[3]}); break;
        case 5: crsf.send_tele_Voltages(srcId, {mv[0], mv[1], mv[2], mv[3], mv[4]}); break;
        case 6: crsf.send_tele_Voltages(srcId, {mv[0], mv[1], mv[2], mv[3], mv[4], mv[5]}); break;
        default: break;
    }
}

// ── Diagnose-Getter (fuer die Web-Debugseite) ──────────────────────────
uint32_t sportGetRawBytesRx()      { return g_sportRawBytesRx; }
uint32_t sportGetPollsSent()       { return g_sportPollsSent; }
uint32_t sportGetValidFrames()     { return g_sportValidFrames; }
uint32_t sportGetCrcErrors()       { return g_sportCrcErrors; }
uint32_t sportGetNoResponseCount() { return g_sportNoResponseCount; }
uint8_t  sportGetLastPollId()      { return lastPollId; }

// 1.8.4: Bus-Scan als JSON-Liste fuer die Weboberflaeche. Nur IDs, die
// schon einmal geantwortet haben. Je ID: Physical ID (1..28), Poll-Byte,
// Alter der letzten Antwort in ms, Anzahl Antworten und die Data-IDs mit
// Anzahl und letztem Rohwert (hex).
String sportScanJson() {
    String j = "{\"polls\":" + String(g_sportScanPolls) + ",\"ids\":[";
    bool first = true;
    unsigned long now = millis();
    for (uint8_t i = 0; i < SPORT_SCAN_IDS; i++) {
        const SportScanEntry& e = sportScan[i];
        if (!e.frames) continue;
        char b[24];
        if (!first) j += ",";
        first = false;
        snprintf(b, sizeof(b), "%02X", sportPollFromIndex(i));
        j += "{\"id\":" + String(i + 1) + ",\"poll\":\"" + b + "\",\"age\":" + String(now - e.lastMs) +
             ",\"frames\":" + String(e.frames) + ",\"d\":[";
        for (uint8_t k = 0; k < e.nDids; k++) {
            if (k) j += ",";
            snprintf(b, sizeof(b), "[\"%04X\",%lu,\"%08lX\"]", e.dids[k],
                     (unsigned long)e.counts[k], (unsigned long)e.vals[k]);
            j += b;
        }
        j += "]}";
    }
    j += "]}";
    return j;
}

// ── S.Port komplett (1.9.0): Telemetrie und Web ───────────────────────
uint8_t sportPackPoll(uint8_t i) {
    if (i < 2) return sportPollIds[i];
    return i < SPORT_NUM_SENSORS ? lipoSensor[i].poll : 0;
}

bool sportGpsFresh() {
    if (!sportSerialPtr) return false;
    unsigned long now = millis();
    return sportFresh(sportLat, now) && sportFresh(sportLon, now);
}

// Ein Eintrag je Telemetrie-Frame. 0..5 = Packs, danach die uebrigen.
enum : uint8_t { ST_GPS = SPORT_NUM_SENSORS, ST_BARO, ST_BATT, ST_RPM, ST_TEMP, ST_AIR, ST_COUNT };

static bool sportSendItem(CRSF& crsf, uint8_t item, unsigned long now) {
    if (item < SPORT_NUM_SENSORS) {
        if (!lipoSensor[item].online) return false;
        sportSendCellsTelemetry(crsf, item);
        return true;
    }
    switch (item) {
        case ST_GPS: {
            if (!sportGpsFresh()) return false;
            int32_t alt = sportFresh(sportBus[SK_GPS_ALT], now) ? sportCmToM(sportBus[SK_GPS_ALT].raw) : 0;
            uint16_t spd = sportFresh(sportBus[SK_GPS_SPEED], now) ? sportKnotsMilliToKmh10(sportBus[SK_GPS_SPEED].raw) : 0;
            uint16_t crs = sportFresh(sportBus[SK_GPS_COURSE], now) ? sportCourse(sportBus[SK_GPS_COURSE].raw) : 0;
            // Satelliten aus T2 des GPS-Sensors (Wert/10), sonst 0
            uint8_t sats = sportFresh(sportSats, now) ? (uint8_t)((sportSats.raw / 10) > 99 ? 99 : sportSats.raw / 10) : 0;
            crsf.send_tele_GPS(sportGpsDegE7(sportLat.raw), sportGpsDegE7(sportLon.raw), spd, crs, (uint16_t)alt, sats);
            return true;
        }
        case ST_BARO: {
            bool a = sportFresh(sportBus[SK_ALT], now), v = sportFresh(sportBus[SK_VSPEED], now);
            if (!a && !v) return false;
            crsf.send_tele_Baro_Altitude(a ? sportCmToDm(sportBus[SK_ALT].raw) : 0,
                                         v ? (int16_t)(int32_t)sportBus[SK_VSPEED].raw : 0);
            return true;
        }
        case ST_BATT: {
            bool u = sportFresh(sportBus[SK_VFAS], now), c = sportFresh(sportBus[SK_CURR], now);
            if (!u && !c) return false;
            uint8_t fuel = 0;
            if (sportFresh(sportBus[SK_FUEL], now)) fuel = sportBus[SK_FUEL].raw > 100 ? 100 : (uint8_t)sportBus[SK_FUEL].raw;
            crsf.send_tele_Battery_Sensor(u ? sportCentiToDeci(sportBus[SK_VFAS].raw) : 0,
                                          c ? (uint16_t)sportBus[SK_CURR].raw : 0, 0, fuel);
            return true;
        }
        case ST_RPM:
            if (!sportFresh(sportBus[SK_RPM], now)) return false;
            crsf.send_tele_RPM(0, {(int32_t)sportBus[SK_RPM].raw});
            return true;
        case ST_TEMP: {
            bool t1 = sportFresh(sportBus[SK_T1], now), t2 = sportFresh(sportBus[SK_T2], now);
            if (!t1 && !t2) return false;
            int32_t a = t1 ? (int32_t)sportBus[SK_T1].raw * 10 : 0;
            int32_t b = t2 ? (int32_t)sportBus[SK_T2].raw * 10 : 0;
            if (t2) crsf.send_tele_Temp(SPORT_TEMP_SOURCE, {a, b});
            else    crsf.send_tele_Temp(SPORT_TEMP_SOURCE, {a});
            return true;
        }
        case ST_AIR:
            if (!sportFresh(sportBus[SK_AIRSPEED], now)) return false;
            crsf.send_tele_Airspeed(sportKnots10ToKmh10(sportBus[SK_AIRSPEED].raw));
            return true;
    }
    return false;
}

void sportSendBusTelemetry(CRSF& crsf) {
    if (!sportSerialPtr) return;
    static uint8_t next = 0;
    unsigned long now = millis();
    uint8_t sent = 0;
    for (uint8_t n = 0; n < ST_COUNT && sent < 2; n++) {
        uint8_t item = next;
        next = (uint8_t)((next + 1) % ST_COUNT);
        if (sportSendItem(crsf, item, now)) sent++;
    }
}

String sportBusJson() {
    unsigned long now = millis();
    String j = "{";
    bool first = true;
    auto add = [&](const char* k, const String& v) {
        if (!first) j += ",";
        first = false;
        j += "\""; j += k; j += "\":"; j += v;
    };
    if (sportGpsFresh()) {
        String g = "{\"lat\":" + String(sportGpsDegE7(sportLat.raw) / 1e7, 6) +
                   ",\"lon\":" + String(sportGpsDegE7(sportLon.raw) / 1e7, 6);
        if (sportFresh(sportBus[SK_GPS_ALT], now))    g += ",\"alt\":" + String(sportCmToM(sportBus[SK_GPS_ALT].raw));
        if (sportFresh(sportBus[SK_GPS_SPEED], now))  g += ",\"kmh\":" + String(sportKnotsMilliToKmh10(sportBus[SK_GPS_SPEED].raw) / 10.0f, 1);
        if (sportFresh(sportBus[SK_GPS_COURSE], now)) g += ",\"crs\":" + String(sportCourse(sportBus[SK_GPS_COURSE].raw) / 100.0f, 1);
        add("gps", g + "}");
    }
    if (sportFresh(sportSats, now)) add("sats", String(sportSats.raw / 10));
    if (sportFresh(sportBus[SK_ALT], now))      add("alt", String((int32_t)sportBus[SK_ALT].raw / 100.0f, 2));
    if (sportFresh(sportBus[SK_VSPEED], now))   add("vs", String((int32_t)sportBus[SK_VSPEED].raw / 100.0f, 2));
    if (sportFresh(sportBus[SK_VFAS], now))     add("vfas", String(sportBus[SK_VFAS].raw / 100.0f, 2));
    if (sportFresh(sportBus[SK_CURR], now))     add("curr", String(sportBus[SK_CURR].raw / 10.0f, 1));
    if (sportFresh(sportBus[SK_FUEL], now))     add("fuel", String(sportBus[SK_FUEL].raw));
    if (sportFresh(sportBus[SK_RPM], now))      add("rpm", String(sportBus[SK_RPM].raw));
    if (sportFresh(sportBus[SK_T1], now))       add("t1", String((int32_t)sportBus[SK_T1].raw));
    if (sportFresh(sportBus[SK_T2], now))       add("t2", String((int32_t)sportBus[SK_T2].raw));
    if (sportFresh(sportBus[SK_AIRSPEED], now)) add("air", String(sportKnots10ToKmh10(sportBus[SK_AIRSPEED].raw) / 10.0f, 1));
    j += "}";
    return j;
}

#endif // ARDUINO
