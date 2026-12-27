// uart_roles.cpp - RC_Common, siehe uart_roles.h
#include "uart_roles.h"

static const char* const ROLE_NAMES[UROLE_COUNT] = {"Aus", "CRSF", "S.Port", "GPS", "Raw", "Leck"};

const char* uartRoleName(uint8_t role) {
    return role < UROLE_COUNT ? ROLE_NAMES[role] : ROLE_NAMES[UROLE_OFF];
}

const char* uartRoleOptions() { return "Aus;CRSF;S.Port;GPS;Raw;Leck"; }

uint8_t uartRoleClamp(int raw) {
    return (raw >= 0 && raw < UROLE_COUNT) ? (uint8_t)raw : UROLE_OFF;
}

uint32_t uartRoleDefaultBaud(uint8_t role) {
    switch (role) {
        case UROLE_CRSF:  return 420000;
        case UROLE_SPORT: return 57600;
        case UROLE_GPS:   return UART_BAUD_AUTO;
        case UROLE_RAW:   return 115200;
        default:          return 0;
    }
}

bool uartRoleSingleInstance(uint8_t role) {
    // 1.13.0: Leck nicht mehr, jeder Port hat seinen eigenen Fuehler (leak_sensor.h)
    return role == UROLE_SPORT || role == UROLE_GPS || role == UROLE_RAW;
}

uint8_t uartRoleResolveSecond(uint8_t first, uint8_t second, bool* duplicate) {
    bool dup = (second == first) && uartRoleSingleInstance(second);
    if (duplicate) *duplicate = dup;
    return dup ? UROLE_OFF : second;
}

const uint32_t UART_BAUD_LIST[UART_BAUD_COUNT] = {UART_BAUD_AUTO, 9600, 19200, 38400, 57600, 115200, 230400, 420000};

const char* uartBaudOptions() { return "Auto;9600;19200;38400;57600;115200;230400;420000"; }

uint8_t uartBaudToIndex(uint32_t baud) {
    if (baud == UART_BAUD_AUTO) return 0;
    uint8_t best = 1;
    uint32_t bestDiff = 0xFFFFFFFFu;
    for (uint8_t i = 1; i < UART_BAUD_COUNT; i++) {
        uint32_t d = baud > UART_BAUD_LIST[i] ? baud - UART_BAUD_LIST[i] : UART_BAUD_LIST[i] - baud;
        if (d < bestDiff) { bestDiff = d; best = i; }
    }
    return best;
}

uint32_t uartBaudFromIndex(uint8_t index) {
    return UART_BAUD_LIST[index < UART_BAUD_COUNT ? index : UART_BAUD_COUNT - 1];
}

bool uartBaudValid(uint32_t baud) {
    return baud == UART_BAUD_AUTO || (baud >= 1200 && baud <= 2000000);
}

uint32_t uartBaudStart(uint8_t role, uint32_t baud) {
    if (baud != UART_BAUD_AUTO && baud != 0) return baud;
    if (role == UROLE_GPS) return 9600;
    uint32_t b = uartRoleDefaultBaud(role);
    return b ? b : 115200;
}

uint8_t uartRoleFromSoundBasisLegacy(int legacy) {
    switch (legacy) {
        case 1:  return UROLE_CRSF;
        case 2:  return UROLE_SPORT;
        case 4:  return UROLE_RAW;
        case 5:  return UROLE_GPS;
        default: return UROLE_OFF;   // 0 Aus, 3 Hott (nie umgesetzt), ungueltig
    }
}

uint8_t uartRoleFromSoundMiniLegacy(int legacy) {
    switch (legacy) {
        case 1:  return UROLE_CRSF;
        case 2:  return UROLE_SPORT;
        case 3:  return UROLE_RAW;
        case 4:  return UROLE_GPS;
        default: return UROLE_OFF;
    }
}

uint8_t uartRoleFromMultiswitchLegacy(int legacy) {
    return (legacy >= 0 && legacy <= 3) ? (uint8_t)legacy : UROLE_OFF;
}

// ── S.Port-Sensoren ─────────────────────────────────────────────────────
// Poll-Bytes der Physical IDs 1..28 (ID-Bits 0-4, Paritaet in Bit 5-7)
static const uint8_t SPORT_POLL_BYTES[SPORT_ID_COUNT] = {
    0x00, 0xA1, 0x22, 0x83, 0xE4, 0x45, 0xC6, 0x67, 0x48, 0xE9, 0x6A, 0xCB, 0xAC, 0x0D,
    0x8E, 0x2F, 0xD0, 0x71, 0xF2, 0x53, 0x34, 0x95, 0x16, 0xB7, 0x98, 0x39, 0xBA, 0x1B};

uint8_t sportPollToIndex(uint8_t poll) {
    for (uint8_t i = 0; i < SPORT_ID_COUNT; i++) if (SPORT_POLL_BYTES[i] == poll) return i;
    return 0xFF;
}

uint8_t sportPollFromIndex(uint8_t index) {
    return index < SPORT_ID_COUNT ? SPORT_POLL_BYTES[index] : SPORT_POLL_DEFAULT[0];
}

const char* sportPollOptions() {
    return "ID 1 (00);ID 2 (A1);ID 3 (22);ID 4 (83);ID 5 (E4);ID 6 (45);ID 7 (C6);"
           "ID 8 (67);ID 9 (48);ID 10 (E9);ID 11 (6A);ID 12 (CB);ID 13 (AC);ID 14 (0D);"
           "ID 15 (8E);ID 16 (2F);ID 17 (D0);ID 18 (71);ID 19 (F2);ID 20 (53);ID 21 (34);"
           "ID 22 (95);ID 23 (16);ID 24 (B7);ID 25 (98);ID 26 (39);ID 27 (BA);ID 28 (1B)";
}

const char* sportSourceOptions() { return "1+2;3+4;5+6;7+8;9+10;11+12;13+14;15+16"; }

uint8_t sportSourceBase(uint8_t index) {
    return index < SPORT_SRC_COUNT ? (uint8_t)(1 + 2 * index) : 1;
}

uint8_t sportSourceClamp(int raw) {
    return (raw >= 0 && raw < SPORT_SRC_COUNT) ? (uint8_t)raw : 0;
}
