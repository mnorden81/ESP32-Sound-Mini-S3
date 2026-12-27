// uart_roles.h - RC_Common: Rollen der Zusatz-UARTs (Port/UART B und C)
//
// Eine Liste fuer alle Module. Die Nummer ist zugleich der Wert im NVS, im
// Web-Dropdown und im Lua-Menue (TEXT_SELECTION-Index). Neue Rollen nur
// hinten anhaengen, damit gespeicherte Werte gueltig bleiben.
//
// Ohne Arduino-Abhaengigkeit, laeuft auch in den Host-Tests (tests/).
#ifndef RC_UART_ROLES_H
#define RC_UART_ROLES_H

#include <stdint.h>

// Bewusst Konstanten statt enum: der Arduino-Prototyp-Generator setzt
// Funktionsprototypen vor eigene Typen, ein enum als Parameter- oder
// Rueckgabetyp im .ino baut dann nicht.
static constexpr uint8_t UROLE_OFF   = 0;   // Port aus
static constexpr uint8_t UROLE_CRSF  = 1;   // Modulkette (CRSF-Router), nur wenn Port A CRSF ist
static constexpr uint8_t UROLE_SPORT = 2;   // FrSky S.Port Master (FLVSS/MLVSS LiPo-Zellen)
static constexpr uint8_t UROLE_GPS   = 3;   // NMEA-GPS (CRSF-GPS-Telemetrie)
static constexpr uint8_t UROLE_RAW   = 4;   // UART offen, Firmware wertet nichts aus
static constexpr uint8_t UROLE_LECK  = 5;   // Leckagesensor (Wasserfuehler an RX, optional TX als Versorgung), seit 1.8.0
static constexpr uint8_t UROLE_COUNT = 6;

// Anzeigename ("Aus" auch fuer ungueltige Werte)
const char* uartRoleName(uint8_t role);
// ";"-getrennte Liste aller Rollen in Nummernreihenfolge, fuer Lua und Web
const char* uartRoleOptions();
// Ungueltige/alte Werte -> UROLE_OFF
uint8_t     uartRoleClamp(int raw);
// Vorschlag beim Wechsel der Rolle: Protokoll-Baudrate, bei GPS
// UART_BAUD_AUTO (0 = keine, Baudrate unveraendert)
uint32_t    uartRoleDefaultBaud(uint8_t role);
// Rolle darf nur auf einem Port laufen (S.Port, GPS, Raw haben einen Zustand).
// Leck darf seit 1.13.0 auf beiden Ports laufen (je ein Fuehler).
bool        uartRoleSingleInstance(uint8_t role);

// Zwei Ports mit Rolle: gleiche Einzel-Rolle auf beiden -> zweiter Port aus.
// Liefert die Rolle fuer den zweiten Port; *duplicate = true, wenn sie
// deshalb abgeschaltet wurde.
uint8_t     uartRoleResolveSecond(uint8_t first, uint8_t second, bool* duplicate);

// Baudraten-Auswahl fuer das Lua-Menue (TEXT_SELECTION, 1 Byte) und das
// Web-Dropdown. Eintrag 0 ist "Auto" (gespeichert als UART_BAUD_AUTO):
// GPS sucht die Baudrate selbst (gps_autobaud.h), die anderen Rollen nehmen
// ihre Protokoll-Baudrate (uartRoleDefaultBaud).
static constexpr uint32_t UART_BAUD_AUTO = 1;   // keine echte Baudrate
static constexpr uint8_t UART_BAUD_COUNT = 8;
extern const uint32_t UART_BAUD_LIST[UART_BAUD_COUNT];
const char* uartBaudOptions();
// Index des passenden oder naechstgelegenen Eintrags ("Auto" nur exakt)
uint8_t     uartBaudToIndex(uint32_t baud);
uint32_t    uartBaudFromIndex(uint8_t index);
// Gespeicherter Wert gueltig? (UART_BAUD_AUTO oder 1200..2000000)
bool        uartBaudValid(uint32_t baud);
// Baudrate, mit der ein Port startet: "Auto" -> Protokoll-Baudrate der
// Rolle, bei GPS die erste Rate der Suche (9600)
uint32_t    uartBaudStart(uint8_t role, uint32_t baud);

// ── Umrechnung alter NVS-Werte (Nummern vor RC_Common 1.0.0) ─────────────
// Soundmodul Basis bis v7.20: 0 Aus, 1 CRSF, 2 S.Port, 3 Hott (nie
// umgesetzt), 4 Raw, 5 GPS
uint8_t uartRoleFromSoundBasisLegacy(int legacy);
// Soundmodul Mini bis v0.02: 0 Aus, 1 CRSF, 2 S.Port, 3 Raw, 4 GPS
uint8_t uartRoleFromSoundMiniLegacy(int legacy);
// RC-Multiswitch bis v4.04: 0 Aus, 1 CRSF, 2 S.Port, 3 GPS (gleich)
uint8_t uartRoleFromMultiswitchLegacy(int legacy);

// ── S.Port-Sensoren (FLVSS/MLVSS), seit RC_Common 1.6.0 ──────────────────
// Physical ID 1..28 (Zaehlweise wie EdgeTX/FrSky-Tools, Hex = Poll-Byte auf
// dem Bus). Werkseinstellung FLVSS: ID 2 (A1). Zwei Sensoren am selben Port
// brauchen verschiedene IDs, darum Sensor 2 ab Werk ID 3 (22).
static constexpr uint8_t SPORT_ID_COUNT = 28;
static constexpr uint8_t SPORT_POLL_DEFAULT[2] = {0xA1, 0x22};
// Poll-Byte zu Index 0..27 (= Physical ID - 1), unbekannt -> 0xFF
uint8_t     sportPollToIndex(uint8_t poll);
uint8_t     sportPollFromIndex(uint8_t index);   // ungueltig -> 0xA1
// "ID 1 (00);ID 2 (A1);..." fuer Lua und Web
const char* sportPollOptions();
// Zellen-Quelle der CRSF-Telemetrie (Frame 0x0E): Sensor 1 sendet als
// Quelle base, Sensor 2 als base + 1. Mehrere Module mit LiPo-Sensoren
// brauchen verschiedene Quellen, sonst ueberschreiben sie sich im Sender.
// Index 0..7 -> Quelle 1+2, 3+4, ..., 15+16 (Index 0 = bisheriges Verhalten)
static constexpr uint8_t SPORT_SRC_COUNT = 8;
const char* sportSourceOptions();
uint8_t     sportSourceBase(uint8_t index);      // ungueltig -> 1
uint8_t     sportSourceClamp(int raw);           // ungueltig -> 0

#endif
