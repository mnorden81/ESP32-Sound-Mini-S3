#ifndef SPORT_DECODE_H
#define SPORT_DECODE_H

/*
 * sport_decode.h  –  RC_Common 1.9.0
 *
 * Reine Umrechnungen FrSky S.Port -> CRSF, ohne Arduino (Host-Tests in
 * tests/test_common.cpp). Benutzt von sport_lipo.cpp (S.Port-Master).
 *
 * Data-IDs (FrSky, je Sensor 16 Instanzen, untere 4 Bit = Instanz):
 *   0x0100 Hoehe (cm)            -> CRSF 0x09 Baro-Hoehe (dm)
 *   0x0110 Steigen (cm/s)        -> CRSF 0x09 Steigen (cm/s)
 *   0x0200 Strom (0,1 A)         -> CRSF 0x08 Akku Strom (0,1 A)
 *   0x0210 Spannung VFAS (0,01 V)-> CRSF 0x08 Akku Spannung (0,1 V)
 *   0x0300 Zellen (FLVSS)        -> CRSF 0x0E Spannungen (sport_lipo.cpp)
 *   0x0400 / 0x0410 Temp T1/T2 (°C) -> CRSF 0x0D Temperatur (0,1 °C)
 *   0x0500 Drehzahl (U/min)      -> CRSF 0x0C Drehzahl
 *   0x0600 Tank (%)              -> CRSF 0x08 Akku Rest (%)
 *   0x0800 GPS Breite/Laenge     -> CRSF 0x02 GPS (Grad * 1e7)
 *   0x0820 GPS Hoehe (cm)        -> CRSF 0x02 Hoehe (m)
 *   0x0830 GPS Geschw. (0,001 kn)-> CRSF 0x02 Geschw. (0,1 km/h)
 *   0x0840 GPS Kurs (0,01 Grad)  -> CRSF 0x02 Kurs (0,01 Grad)
 *   0x0A00 Fahrtmesser (0,1 kn)  -> CRSF 0x0A Airspeed (0,1 km/h)
 */

#include <stdint.h>

enum SportKind : uint8_t {
    SK_NONE = 0,
    SK_ALT, SK_VSPEED, SK_CURR, SK_VFAS, SK_CELLS, SK_T1, SK_T2, SK_RPM, SK_FUEL,
    SK_GPS_LATLON, SK_GPS_ALT, SK_GPS_SPEED, SK_GPS_COURSE, SK_AIRSPEED,
    SK_COUNT
};

inline SportKind sportKind(uint16_t dataId) {
    switch (dataId & 0xFFF0) {
        case 0x0100: return SK_ALT;
        case 0x0110: return SK_VSPEED;
        case 0x0200: return SK_CURR;
        case 0x0210: return SK_VFAS;
        case 0x0300: return SK_CELLS;
        case 0x0400: return SK_T1;
        case 0x0410: return SK_T2;
        case 0x0500: return SK_RPM;
        case 0x0600: return SK_FUEL;
        case 0x0800: return SK_GPS_LATLON;
        case 0x0820: return SK_GPS_ALT;
        case 0x0830: return SK_GPS_SPEED;
        case 0x0840: return SK_GPS_COURSE;
        case 0x0A00: return SK_AIRSPEED;
        default:     return SK_NONE;
    }
}

// GPS 0x0800: Bit 31 = Laenge (sonst Breite), Bit 30 = negativ (S/W),
// Bit 0-29 = Minuten * 10000. Ergebnis Grad * 1e7 (CRSF).
inline bool sportGpsIsLon(uint32_t raw) { return (raw & 0x80000000UL) != 0; }
inline int32_t sportGpsDegE7(uint32_t raw) {
    int64_t v = (int64_t)(raw & 0x3FFFFFFFUL) * 100 / 6;   // min*1e4 -> grad*1e7
    return (int32_t)((raw & 0x40000000UL) ? -v : v);
}
// 0,001 kn -> 0,1 km/h
inline uint16_t sportKnotsMilliToKmh10(uint32_t raw) {
    uint32_t v = (uint32_t)(((uint64_t)raw * 1852 + 50000) / 100000);
    return v > 0xFFFF ? 0xFFFF : (uint16_t)v;
}
// 0,1 kn -> 0,1 km/h
inline uint16_t sportKnots10ToKmh10(uint32_t raw) {
    uint32_t v = (uint32_t)(((uint64_t)raw * 1852 + 500) / 1000);
    return v > 0xFFFF ? 0xFFFF : (uint16_t)v;
}
// cm (vorzeichenbehaftet) -> m, gerundet
inline int32_t sportCmToM(uint32_t raw) {
    int32_t cm = (int32_t)raw;
    return cm >= 0 ? (cm + 50) / 100 : -((-cm + 50) / 100);
}
// cm -> dm (Baro-Hoehe)
inline int32_t sportCmToDm(uint32_t raw) {
    int32_t cm = (int32_t)raw;
    return cm >= 0 ? (cm + 5) / 10 : -((-cm + 5) / 10);
}
// 0,01 V -> 0,1 V
inline uint16_t sportCentiToDeci(uint32_t raw) {
    uint32_t v = (raw + 5) / 10;
    return v > 0xFFFF ? 0xFFFF : (uint16_t)v;
}
// Kurs 0,01 Grad bleibt, auf 0..35999 begrenzt
inline uint16_t sportCourse(uint32_t raw) { return (uint16_t)(raw % 36000UL); }

#endif // SPORT_DECODE_H
