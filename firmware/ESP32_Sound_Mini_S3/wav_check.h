#ifndef WAV_CHECK_H
#define WAV_CHECK_H

/*
 * wav_check.h  -  Pruefung des WAV-Kopfs beim Hochladen
 *
 * Gleiche Datei in allen Soundmodulen (Sound Mini, Sound-Basis,
 * Multiswitch-Sound). Prueft die ersten Bytes einer hochgeladenen Datei,
 * BEVOR die alte Datei gleichen Namens geloescht wird. Die Grenzen sind
 * genau die des Abspielers (XT_I2S_Audio.cpp): unkomprimiertes PCM,
 * 8 oder 16 Bit, mono oder stereo, hoechstens 48000 Hz.
 *
 * Die Weboberflaeche prueft dasselbe schon im Browser, bevor sie etwas
 * schickt. Diese zweite Pruefung im Modul schuetzt bei anderen Werkzeugen.
 *
 * Rueckgabe: nullptr = in Ordnung, sonst ein Fehlercode fuer die
 * Weboberflaeche (Klartext dort in errText()):
 *   wav_short    weniger als 12 Bytes bzw. Datei unter 44 Bytes
 *   wav_mp3      MP3-Datei (ID3 oder MPEG-Frame) mit .wav-Endung
 *   wav_riff     Kennung "RIFF" fehlt
 *   wav_wave     Kennung "WAVE" fehlt
 *   wav_nofmt    Teil "fmt" fehlt (data vor fmt)
 *   wav_format   komprimiert (nicht PCM)
 *   wav_bits     nicht 8 oder 16 Bit
 *   wav_channels nicht 1 oder 2 Kanaele
 *   wav_rate     ueber 48000 Hz
 * Steht der fmt-Teil nicht in den gelieferten Bytes (sehr grosse Zusatz-
 * Teile davor), gilt die Datei als in Ordnung - der Abspieler prueft beim
 * Oeffnen ohnehin noch einmal.
 *
 * Reine Logik ohne Arduino-Abhaengigkeit. Rueckgabetyp bewusst const char*
 * (kein eigener enum-Typ, siehe Arduino-Prototyp-Falle).
 */

#include <stdint.h>
#include <stddef.h>

static constexpr size_t WAV_CHECK_HDR = 512;   // so viele Bytes werden vorab gepuffert

static inline uint32_t wavLe32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint16_t wavLe16(const uint8_t* p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}
static inline bool wavTag(const uint8_t* p, const char* t) {
    return p[0] == (uint8_t)t[0] && p[1] == (uint8_t)t[1] && p[2] == (uint8_t)t[2] && p[3] == (uint8_t)t[3];
}

// buf/len = Dateianfang, total = gesamte Dateigroesse soweit bekannt
// (0 = unbekannt, z.B. mitten im Upload).
static inline const char* wavCheckHeader(const uint8_t* buf, size_t len, uint32_t total) {
    if (len < 12 || (total > 0 && total < 44)) return "wav_short";
    if (!wavTag(buf, "RIFF")) {
        if (buf[0] == 'I' && buf[1] == 'D' && buf[2] == '3') return "wav_mp3";
        if (buf[0] == 0xFF && (buf[1] & 0xE0) == 0xE0)       return "wav_mp3";
        return "wav_riff";
    }
    if (!wavTag(buf + 8, "WAVE")) return "wav_wave";

    size_t o = 12;
    while (o + 8 <= len) {
        uint32_t clen = wavLe32(buf + o + 4);
        if (wavTag(buf + o, "fmt ")) {
            if (o + 8 + 16 > len) return nullptr;          // fmt angeschnitten: Abspieler prueft
            const uint8_t* f = buf + o + 8;
            uint16_t fmt  = wavLe16(f);
            uint16_t ch   = wavLe16(f + 2);
            uint32_t rate = wavLe32(f + 4);
            uint16_t bits = wavLe16(f + 14);
            // WAVE_FORMAT_EXTENSIBLE: eigentliches Format steht im SubFormat
            if (fmt == 0xFFFE && clen >= 40 && o + 8 + 26 <= len) fmt = wavLe16(f + 24);
            if (fmt != 1)              return "wav_format";
            if (bits != 8 && bits != 16) return "wav_bits";
            if (ch != 1 && ch != 2)    return "wav_channels";
            if (rate > 48000)          return "wav_rate";
            return nullptr;
        }
        if (wavTag(buf + o, "data")) return "wav_nofmt";    // data vor fmt: kein gueltiges WAV
        o += 8 + (size_t)clen + (clen & 1);
    }
    return nullptr;   // fmt nicht in den ersten Bytes - Abspieler prueft
}

#endif
