/*
   Soundmodul Mini (ESP32-S3 / ESP32-C3) - Soundmodul-Firmware fuer RC-Modelle
   PiperPilot

   Abgeleitet von ESP32-RC-Sound v7.19 (github.com/mnorden81/
   mnorden81-ESP32-Sound-bidirectional_code), reduziert auf:
     - nur CRSF als RC-Bus (Port A), busbasiert: kein SBUS, keine PWM-/
       GPIO-Eingaenge, keine Hardware-Varianten V1/V2/V3
     - Motorsound (start/loop/shut) + 4 Zusatzsounds
   Unveraendert uebernommen: Motorlogik (Gasrampe, Standgas-Verzoegerung,
   Tonhoehe folgt Gas), Port B (zweiter UART, Rolle waehlbar), Port C
   (GPS), Weboberflaeche mit Sound-Upload und OTA, CRSF-/Lua-Menue,
   WLAN-Failsafe. Seit v0.03 kommen CRSF, UART-Rollen, S.Port, GPS,
   Lua-Menue-Tabelle, gemeinsame Einstellungen, WLAN-Failsafe, Status-LED
   und OTA aus RC_Common (gleiche Basis wie Multiswitch und Soundmodul V7).
   Seit v0.04 liegen Einstellungs-Backups im Flash (RC_Common 1.2.0,
   config_backup), das Mini hat keine SD-Karte.

   Versionsgeschichte: siehe CHANGELOG.md im Hauptordner des Repos.

   ── Quellen (Motor EIN und Sound 1-4) ─────────────────────────────────
   BUS Kanal Low/High (1-16), Einkanal (1-8, Schalter an der eigenen
   WM-Adresse), MKan (1-16, zwei frei waehlbare CRSF-Gruppenadressen),
   Dauerbetrieb, Deaktiviert.
   Rohwerte wie in V7 (0-15, 20-35, 70-77, 80-95, 200, 999), damit
   Konfigurationsdateien austauschbar bleiben.

   ── Pins ──────────────────────────────────────────────────────────────
   Siehe pins.h (vorlaeufig, wird in Schritt 5 am Board geprueft).

   ── Das Port-Modell ───────────────────────────────────────────────────
   Port A = CRSF (Serial0 an den RX/TX-Pins des Boards), fest. Port C nur
            beim S3. Mit Funk als Teilnehmer bleibt Port A frei (v0.14).
   Port B = Hardware-UART1 (Serial1), Port C = Hardware-UART2 (Serial2).
            Rolle je Port waehlbar in Web UND CRSF/Lua-Menue (RC_Common,
            uart_roles.h): Aus, CRSF (Modulkette: der CRSF-Router reicht
            Frames zwischen Port A und Port B/C weiter), S.Port-Master
            (LiPo-Telemetrie), GPS (CRSF-GPS-Telemetrie) oder Raw-UART, je
            mit eigener Baudrate. S.Port, GPS und Raw nur auf einem Port;
            doppelt gewaehlt laeuft die Rolle auf Port B, Port C bleibt aus.
            CRSF darf auf beiden Ports laufen.

   ── WLAN & Weboberflaeche ─────────────────────────────────────────────
   Der Access Point laesst sich einschalten ueber:
     - "WLAN dauerhaft an" (Default AN)
     - BOOT-Taste: nach dem Einschalten innerhalb von 3 s kurz druecken
       (nur wenn "WLAN dauerhaft an" AUS ist, LED blinkt blau), im Betrieb
       2-5 s halten und loslassen; 10-15 s = Werkseinstellung (v0.19)
     - Schalter im Web-Tab "WiFi" bzw. Lua-Feld "WLAN jetzt" (sofort,
       nicht persistiert)
     - Auto-Failsafe: schaltet ein, wenn laenger als die eingestellte Zeit
       kein gueltiges CRSF-Signal anliegt; schaltet NIE automatisch aus
       (sonst bricht eine laufende Konfiguration/OTA ab).

   ── CRSF-/Lua-Parametermenue ──────────────────────────────────────────
   62 Feld-IDs, lueckenlos 1..62 (Tabelle in buildLuaMenu()), Liste direkt beim
   Parameter-System weiter unten. CRSF-Busadresse 0xC0+WM-Adresse und
   Telemetrie-Zeitslot nach dem Wilhelm-Meier-Schema.

   ── Module ────────────────────────────────────────────────────────────
   config.cpp/.h          Persistente Konfiguration (NVS)
   WebServerManager.cpp   Weboberflaeche, REST-API, OTA-Update
   XT_I2S_Audio.cpp/.h    WAV-Wiedergabe ueber I2S
   sound_store.cpp/.h     Sound-Speicher Flash (LittleFS)
   mem_info.cpp/.h        Speicherbelegung Flash/RAM fuer Web und Lua
   RC_Common/             Gemeinsame Basis aller ESP32-Module (identische
                          Kopie wie im Soundmodul V7 und im Multiswitch):
                          CRSF mit Router, UART-Rollen, S.Port, GPS,
                          Lua-Menue, Einstellungen, WLAN-Failsafe, LED, OTA
   pins.h                 Pinbelegung
*/

#include <Arduino.h>
#include "XT_I2S_Audio.h"
#include <WiFi.h>
#include "src/RC_Common/rc_common.h"
#include "src/RC_Common/CRSF_ESP32/crsf_esp32.h"
#include "config.h"
#include "pins.h"
#include "WebServerManager.h"
#include "src/RC_Common/uart_ports.h"     // Port B/C: Rollen starten, Telemetrie
#include "src/RC_Common/sport_bus.h"
#include "src/RC_Common/lua_menu.h"       // CRSF-/Lua-Menue als Tabelle
#include "src/RC_Common/wifi_failsafe.h"
#include "src/RC_Common/status_led.h"
#include "src/RC_Common/funk_link.h"     // v0.14: Funk (ESP-NOW)
#include "src/RC_Common/factory_reset.h" // v0.19: Werkseinstellung + Rueckhol-Kopie
#include "src/RC_Common/rc_restart.h"    // v0.36: einheitlicher Neustart
#include "sound_store.h"
#include "mem_info.h"
#include "sound_map.h"

uint16_t Version = 36; // Firmware-Version fuer Web-/Lua-Anzeige: major*100+minor (16 -> "0.16")
char versionString[6];
// Port C (GPS) kann beim Mini nicht mit Port A kollidieren (CRSF-only). Die
// Variable bleibt, weil die Weboberflaeche sie im Debug-JSON meldet.
bool gpsPinConflict = false;

// ── Zustand ───────────────────────────────────────────────────────────
bool Sound_on[RCSOUND_NUM_SLOTS]     = {};
bool Sound_play[RCSOUND_NUM_SLOTS]   = {};
bool Sound_on_web[RCSOUND_NUM_SLOTS] = {};

bool Sound_on_Motor       = false;
bool Sound_on_Motor_state = false;
bool engine_break         = false;
unsigned long shutdown_timer = 0;

enum Engine_State : uint8_t { OFF, STARTING, RUNNING, STOPPING };
volatile uint8_t engine_State = OFF;

// Boot-Snapshot: Rolle/Baudrate von Port B und Port C werden
// einmalig in setup() aus config uebernommen. Aendern ueber Web/Lua schreibt
// sofort in config, wirkt aber erst nach einem Neustart - die UARTs sind
// dann schon initialisiert und werden im Betrieb nicht umgeschaltet.
uint8_t  PortB_Role_boot        = UROLE_OFF;
uint32_t PortB_Baud_boot        = 420000;
uint8_t  PortC_Role_boot        = UROLE_OFF;
uint32_t PortC_Baud_boot        = 9600;
bool     PortC_Duplicate_boot   = false;   // Port C hatte dieselbe Rolle wie Port B -> aus
// Port A (CRSF) belegt Serial0 (UART0 an den RX/TX-Header-Pins, frei, weil
// die Konsole ueber USB laeuft), Port B Serial1, Port C Serial2 (v0.14,
// vorher Port A Serial2 und Port C Serial0).
// ESP32-C3 (v0.09): kein Serial2 -> Port A auf UART0, Port C entfaellt.
#if defined(BOARD_C3_PRO_MINI)
static HardwareSerial* const PORTA_SERIAL = &Serial0;
static HardwareSerial* const PORTB_SERIAL = &Serial1;
static HardwareSerial* const PORTC_SERIAL = nullptr;   // gibt es nicht
#else
static HardwareSerial* const PORTA_SERIAL = &Serial0;
static HardwareSerial* const PORTB_SERIAL = &Serial1;
static HardwareSerial* const PORTC_SERIAL = &Serial2;
#endif
// Port B und C fuer RC_Common (uart_ports.h)
static UartPort uartPorts[2] = {
    {"Port B", PORTB_SERIAL, PIN_PORTB_RX, PIN_PORTB_TX, UROLE_OFF, 0, UROLE_OFF, false, false},
    {"Port C", PORTC_SERIAL, PIN_PORTC_RX, PIN_PORTC_TX, UROLE_OFF, 0, UROLE_OFF, false, false},
};
// RGB-LED des S3-Zero: Status von Port A (RC_Common, status_led.h)
static StatusLed statusLed;

uint16_t einkanal_Data = 0;   // 1 Bit/Schalter - Quelltyp "Einkanal" 70-77

// Je ein 8-Bit-Wert (1 Bit/Schalter) aus den 2 CRSF-Gruppenadressen sowie
// deren Kombination zu einem 16-Bit-Flachwert - Quelltyp "MKan" 80-95.
uint8_t  einkanal_Gruppe[RCSOUND_NUM_GROUPS] = {};
uint32_t einkanal_Flat16          = 0;

// ── Throttle / Rampe ─────────────────────────────────────────────────
unsigned long previousTime_ramp = 0;
float last_throttle = 0.0f;
float throttle      = 0.0f;

char ssid[32];
char password[64];
unsigned long currentTime = 0;

bool BUS_OK = false;

// ── CRSF ──────────────────────────────────────────────────────────────
CRSF crsf;       // Port A - der Haupt-RC-Bus; mit Port B/C = CRSF zugleich Router der Modulkette

// ── Funk (v0.14, RC_Common funk_link) ─────────────────────────────────
// FunkMode_boot 1 = Zentrale: CRSF vom Kabel (Port A) geht zusaetzlich in
// den Funk (Router-Port D). 2 = Teilnehmer: CRSF kommt nur aus dem Funk,
// Port A bleibt frei, Port B/C geben weiter. 3 = Teilnehmer am ESP-NOW-
// Master von Wilhelm Meier (v0.30, ELRS-Fork, Protokoll v5, ab v0.31 auch v6). Wirkt nach Neustart.
FunkLink funk;              // auch in WebServerManager.cpp
uint8_t  FunkMode_boot = 0;
#define MWset       0x01
#define MWprop      0x02
#define MWset4      0x07
#define MWset4m     0x09
#define Multiswitch 0xA1

static constexpr unsigned long CRSF_TIMEOUT_MS = 2000;
static unsigned long lastCrsfPacket = 0;

static void checkCrsfTimeout() {
    if (millis() - lastCrsfPacket > CRSF_TIMEOUT_MS) BUS_OK = false;
}

uint16_t channel_output[16] = {};

// ── I2S Audio ─────────────────────────────────────────────────────────
XT_I2S_Class I2SAudio(PIN_I2S_LRC, PIN_I2S_BCLK, PIN_I2S_DOUT, I2S_NUM_0);

XT_Wav_Class Sound_loop ("/loop.wav");
XT_Wav_Class Sound_shut ("/shut.wav");
XT_Wav_Class Sound_start("/start.wav");
XT_Wav_Class Sound1("/sound1.wav");   XT_Wav_Class Sound2("/sound2.wav");
XT_Wav_Class Sound3("/sound3.wav");   XT_Wav_Class Sound4("/sound4.wav");

XT_Wav_Class* Sounds[RCSOUND_NUM_SLOTS] = {
    nullptr, &Sound1, &Sound2, &Sound3, &Sound4
};

// ── Vorwaertsdeklarationen ────────────────────────────────────────────
void Config(); void LoadFiles();
void AllocateSoundBuffers(); // reserviert die Sample-Puffer erst in setup() NACH dem WLAN-AP-Start
void einkanalFunctionCRSF(); uint8_t compressSwitches(uint16_t state);
static void updateGroupFromAddress(uint8_t addr, uint8_t bits);
float ramp_throttle(float t); float floatMap(float x,float a,float b,float c,float d);
void handleSound(uint8_t idx, XT_Wav_Class* snd);

// ======== CRSF-Parametersystem ==========================================
//
// v0.14: Feld-IDs neu durchnummeriert (lueckenlos 1..54). Statt je einem
// Ordner pro Sound gibt es einen Ordner "Sounds" mit Auswahl "Sound Nr"
// (gleich in allen Soundmodulen), dazu der Ordner "Funk".
//
//   0: Root  1: Info Version
//   2: Folder Motor {3..14}
//    3: Sel MotorMode  4: Sel EINModus  5: Sel QuelleEIN  6: U8 KanalEIN
//    7: Sel QuelleSpd  8: U8 KanalSpd   9: U8 Vol
//   10: U8 Drzmin  11: U8 Drzmax/2  12: U8 Standgas  13: U8 Rampe  14: U8 Totband
//  15: Folder Sounds {16..22}
//   16: Sel Sound Nr (nur Auswahl, nicht gespeichert)  17: Sel Name (Datei, nur Anzeige)
//   18: Sel Quelle  19: U8 Kanal  20: U8 Volumen  21: Sel Wiedergabe Mode  22: Sel Test Sound
//  23: Folder Einstellungen {24..36}
//   24: U8 Modul Adresse  25/26: U8 Gruppenadr. 1/2 (255=aus)
//   27: Sel Port B Rolle  28: Sel Port B Baudrate  29: Sel Port C Rolle  30: Sel Port C Baudrate
//   31: Sel WLAN jetzt (sofort, nicht gespeichert)  32: Sel Auto-WLAN  33: U8 Auto-WLAN Timeout (s)
//   34: Sel WLAN dauerhaft an  35: Info Sound-Speicher "Flash"  36: Sel LED Farbfolge
//  37: Info Geraetename
//  38: Folder Speicher {39..42} (nur Anzeige): Firmware, Sounds, RAM frei, PSRAM frei
//  43: Folder Sound-Zuordnung {44..46}: Platz (nicht gespeichert), Datei, Groesse
//  47: Folder Funk {48..54}: 48 Betrieb, 49 Kennung, 50 Kanal, 51 Leistung,
//      52 Kanaele alle (Zentrale), 53 Rueckkanal (Teilnehmer), 54 Info Verbindung
//  v0.18 im Ordner Einstellungen: 55 LiPo Sensor 1, 56 LiPo Sensor 2,
//      57 LiPo Quelle (nur sichtbar, wenn Port B oder C S.Port ist)
static constexpr uint8_t SOUNDS_FI        = 15;
static constexpr uint8_t SETTINGS_FI      = 23;
static constexpr uint8_t DEVNAME_FI       = 37;
static constexpr uint8_t MEMORY_FI        = 38;
static constexpr uint8_t SOUNDMAP_FI      = 43;
static constexpr uint8_t FUNK_FI          = 47;
static constexpr uint8_t LIPO_FI          = 55;   // v0.18
static constexpr uint8_t FACTORY_FI       = 58;   // v0.19: Ordner "Werkseinstellung" (58-61)
static constexpr uint8_t LEAK_FI          = 62;   // v0.21: Leckagesensor (62-67, Ordner Einstellungen)
static constexpr uint8_t LEAK2_FI         = 68;   // v0.34: Leckagesensor Port C (68-73)
static constexpr uint8_t RESTART_FI       = 74;   // v0.36: Neustart (Hauptmenue)
static constexpr uint8_t CRSF_PARAM_COUNT = 74;

// ── CRSF-Geraeteadresse + Ping-Slot aus der WM-Adresse (Wilhelm-Meier-Schema) ──
// Adresse = 0xC0 + WM-Adresse, Slot = WM-Adresse * 2. Die Ping-Antwort wird
// erst im eigenen Zeit-Slot gesendet, damit sich mehrere Module nicht
// ueberlappen.
#define CRSF_SLOT_MS 5
static inline uint8_t  crsfAddrFromWM()  { return 0xC0 + (uint8_t)constrain(config.modul_adress, 0, 15); }
static inline uint16_t crsfSlotDelayMs() { return (uint16_t)((uint8_t)constrain(config.modul_adress, 0, 15) * 2) * CRSF_SLOT_MS; }

// ── Typ-Mapping Quelle Motor/Sound EIN ───────────────────────────────
// Typ: 0=BUS-L(0-15) 1=BUS-H(20-35) 5=Einkanal(70-77) 6=MKan(80-95)
//      7=Dauerbetrieb(200) 8=Deaktiviert(999)
// (Typen 2-4 waren in V7 PWM/Pin und entfallen.)
static uint8_t einTyp(int c) {
    if(c==999)return 8; if(c==200)return 7;
    if(c>=80&&c<=95)return 6; if(c>=70&&c<=77)return 5;
    if(c>=20&&c<=35)return 1;
    if(c>=0&&c<=15)return 0; return 8;
}

// Prueft, ob ein "Quelle"-Rohwert gueltig ist. Bewusst NICHT static:
// config.cpp (loadConfig()) und WebServerManager.cpp (handleApiSound(),
// auch beim Konfigurations-Import) nutzen dieselbe Definition. Ein
// ungueltiger Rohwert (z.B. PWM/Pin aus einer V7-Konfiguration) wird auf
// 999 (Deaktiviert) zurueckgesetzt.
bool isValidEinSource(int c) {
    return c==999 || c==200 ||
           (c>=80&&c<=95) || (c>=70&&c<=77) || (c>=20&&c<=35) ||
           (c>=0&&c<=15);
}
static uint8_t einNr(int c) {
    if(c>=80&&c<=95)return c-80+1; if(c>=70&&c<=77)return c-70+1;
    if(c>=20&&c<=35)return c-20+1;
    if(c>=0&&c<=15)return c+1; return 1;
}
static int setEin(uint8_t t, uint8_t nr) {
    uint8_t i=(nr>0)?nr-1:0;
    if(t==0)return min(i,(uint8_t)15);
    if(t==1)return 20+min(i,(uint8_t)15);
    if(t==5)return 70+min(i,(uint8_t)7);
    if(t==6)return 80+min(i,(uint8_t)15);
    if(t==7)return 200; return 999;
}
static uint8_t einMaxNr(uint8_t t) {
    if(t==0||t==1)return 16;
    if(t==5)return 8; if(t==6)return 16; return 1;
}

// ── Quelle Speed: 0-15 = CRSF-Kanal, 999 = Deaktiviert ────────────────
static bool spdActive(int c) { return c>=0&&c<=15; }

static bool testSoundActive[RCSOUND_NUM_SLOTS]={};

// ── CRSF Quelle EIN: Auswahl L/H/EK/MKan/Dauer/Aus ────────────────────
static const char* EIN_SEL_STR = "L;H;EK;MKan;Dauer;Aus";
static uint8_t einSelVal(int cfg) {
    uint8_t t = einTyp(cfg);
    // Auswahl-Index: 0=L,1=H,2=EK,3=MKan,4=Dauer,5=Aus
    if (t==5) return 2; if (t==6) return 3; if (t==7) return 4; if (t>=8) return 5;
    return t; // 0,1
}
static int einSelWrite(uint8_t val, int oldCfg) {
    static const uint8_t selToTyp[] = {0,1,5,6,7,8};
    uint8_t t = (val < 6) ? selToTyp[val] : 8;
    return setEin(t, einNr(oldCfg));
}

// ======== CRSF-/Lua-Parametermenue als Tabelle (RC_Common LuaMenu) =====
// Seit v0.03 steht jedes Feld genau einmal in buildLuaMenu() (Feld-ID,
// Ordner, Typ, Name, Grenzen, Lese-/Schreibfunktion); Senden und Schreiben
// laufen generisch ueber RC_Common/lua_menu.h. Feld-IDs unveraendert (Liste
// oben). Die Kinderlisten der Ordner ergeben sich aus der Reihenfolge.
static LuaItem luaItems[CRSF_PARAM_COUNT + 1];   // + Root
static LuaMenu luaMenu(luaItems, sizeof(luaItems) / sizeof(luaItems[0]));

static void luaShowVersion(uint8_t, LuaView& v, char* buf) {
    snprintf(buf, LUA_VIEW_BUF, "%s Mini " BOARD_SHORT, versionString);
    v.text = buf;
}
static void luaShowDeviceName(uint8_t, LuaView& v, char* buf) {
    snprintf(buf, LUA_VIEW_BUF, "%s (Web aendern)", config.Device_Name);
    v.text = buf;
}
// Ordner "Speicher" (v0.06): arg 0 = Firmware, 1 = Sounds, 2 = RAM, 3 = PSRAM.
// Die Werte werden bei jedem Abruf des Feldes neu gelesen.
static void luaShowMemory(uint8_t a, LuaView& v, char* buf) {
    MemInfo m = memInfoRead();
    const float MB = 1048576.0f;
    if (a == 0)
        snprintf(buf, LUA_VIEW_BUF, "%.2f von %.2f MB (%u%%)", m.appUsed / MB, m.appSize / MB,
                 (unsigned)memPercent(m.appUsed, m.appSize));
    else if (a == 1 && m.fsSize == 0)
        snprintf(buf, LUA_VIEW_BUF, "nicht verfuegbar");
    else if (a == 1)
        snprintf(buf, LUA_VIEW_BUF, "%.2f von %.2f MB (%u%%)", m.fsUsed / MB, m.fsSize / MB,
                 (unsigned)memPercent(m.fsUsed, m.fsSize));
    else if (a == 2)
        snprintf(buf, LUA_VIEW_BUF, "%u KB (min %u KB)", (unsigned)(m.heapFree / 1024),
                 (unsigned)(m.heapMin / 1024));
    else if (m.psramSize == 0)
        snprintf(buf, LUA_VIEW_BUF, "kein PSRAM");
    else
        snprintf(buf, LUA_VIEW_BUF, "%.2f von %.2f MB", m.psramFree / MB, m.psramSize / MB);
    v.text = buf;
}

// v0.11: Quelle im Ordnernamen, z. B. "Sound 3 (L 5)", "Motor (Aus)" (wie ELRS
// selbst, z. B. "TX Power (100mW)"). Das ELRS-Lua laedt den Ordner nach einer
// Aenderung darin neu.
static void luaSourceText(int cfg, char* out, size_t len) {
    static const char* const N[] = {"L", "H", "EK", "MKan", "Dauer", "Aus"};
    uint8_t sel = einSelVal(cfg);
    if (sel > 5) sel = 5;
    if (sel <= 3) snprintf(out, len, "%s %d", N[sel], einNr(cfg));
    else          snprintf(out, len, "%s", N[sel]);
}
static void luaShowMotorFolder(uint8_t, LuaView& v, char* buf) {
    char src[12];
    luaSourceText(config.Source_Start_Sound[0], src, sizeof(src));
    snprintf(buf, LUA_VIEW_BUF, "Motor (%s)", src);
    v.name = buf;
}
static void luaShowSettingsFolder(uint8_t, LuaView& v, char* buf) {
    snprintf(buf, LUA_VIEW_BUF, "Einstellungen (Adr %d)", (int)config.modul_adress);
    v.name = buf;
}

// ── Motor ────────────────────────────────────────────────────────────────
static uint8_t luaGetThrottleMode(uint8_t)          { return (uint8_t)constrain(config.throttle_mode, 0, 1); }
static void    luaSetThrottleMode(uint8_t, uint8_t v){ config.throttle_mode = v; markDirty(); }
static uint8_t luaGetToggle(uint8_t)                { return (uint8_t)constrain(config.engine_on_toggle, 0, 1); }
static void    luaSetToggle(uint8_t, uint8_t v)     { config.engine_on_toggle = v; markDirty(); }
static uint8_t luaGetMinSpeed(uint8_t)              { return (uint8_t)constrain(config.Min_Speed_Sound_0, 0, 200); }
static void    luaSetMinSpeed(uint8_t, uint8_t v)   { config.Min_Speed_Sound_0 = v; markDirty(); }
static uint8_t luaGetMaxSpeed(uint8_t)              { return (uint8_t)constrain(config.Max_Speed_Sound_0 / 2, 50, 255); }
static void    luaSetMaxSpeed(uint8_t, uint8_t v)   { config.Max_Speed_Sound_0 = constrain((int)v * 2, 100, 510); markDirty(); }
static uint8_t luaGetShutdown(uint8_t)              { return (uint8_t)constrain(config.shutdowndelay, 0, 60); }
static void    luaSetShutdown(uint8_t, uint8_t v)   { config.shutdowndelay = v; markDirty(); }
static uint8_t luaGetRamp(uint8_t)                  { return (uint8_t)constrain(config.throttle_ramp, 0, 50); }
static void    luaSetRamp(uint8_t, uint8_t v)       { config.throttle_ramp = v; markDirty(); }
static uint8_t luaGetDeadBand(uint8_t)              { return (uint8_t)constrain(config.throttle_dead_band, 0, 50); }
static void    luaSetDeadBand(uint8_t, uint8_t v)   { config.throttle_dead_band = v; markDirty(); }

// Quelle Speed: 0 = BUS Kanal, 1 = Deaktiviert
static uint8_t luaGetSpdSrc(uint8_t)                { return spdActive(config.Source_Speed_Sound_0) ? 0 : 1; }
static void    luaSetSpdSrc(uint8_t, uint8_t v) {
    if (v == 0) { if (!spdActive(config.Source_Speed_Sound_0)) config.Source_Speed_Sound_0 = 0; }
    else config.Source_Speed_Sound_0 = 999;
    markDirty();
}
// Gesperrtes Kanal-Feld: bleibt ein Zahlenfeld mit festem Wert (min = max).
// Wuerde es zum Info-Feld ("Deaktiviert"), laedt das ELRS-Lua-Skript es nach
// einer Aenderung der Quelle nicht neu (es laedt nur Zahlen-/Auswahlfelder
// nach) - der Kanal liess sich dann erst nach Verlassen des Menues aendern.
// v0.11: zusaetzlich ausgeblendet (CRSF hidden, Typ bleibt Zahl). Ein Lua
// ohne hidden-Unterstuetzung zeigt das gesperrte Feld wie bisher.
static void luaLockChannel(LuaView& v) {
    if (v.value < 1 || v.value > 16) v.value = 1;
    v.min = v.max = v.value;
    v.hidden = true;
}
static void luaShowSpdChannel(uint8_t, LuaView& v, char*) {
    if (!spdActive(config.Source_Speed_Sound_0)) luaLockChannel(v);
}
static uint8_t luaGetSpdChannel(uint8_t)            { return (uint8_t)(config.Source_Speed_Sound_0 + 1); }
static void    luaSetSpdChannel(uint8_t, uint8_t v) {
    if (spdActive(config.Source_Speed_Sound_0)) { config.Source_Speed_Sound_0 = constrain((int)v - 1, 0, 15); markDirty(); }
}

// ── Motor (arg 0) und Sound 1-4 (arg = Sound-Nr.) ────────────────────────
static uint8_t luaGetSource(uint8_t s)              { return einSelVal(config.Source_Start_Sound[s]); }
static void    luaSetSource(uint8_t s, uint8_t v)   { config.Source_Start_Sound[s] = einSelWrite(v, config.Source_Start_Sound[s]); markDirty(); }
static void luaShowChannel(uint8_t s, LuaView& v, char*) {
    uint8_t t = einTyp(config.Source_Start_Sound[s]);
    if (t == 7 || t == 8) {
        luaLockChannel(v);   // Dauerbetrieb/Aus: kein Kanal noetig
    } else {
        v.max = einMaxNr(t);
    }
}
static uint8_t luaGetChannel(uint8_t s)             { return einNr(config.Source_Start_Sound[s]); }
static void    luaSetChannel(uint8_t s, uint8_t v)  { config.Source_Start_Sound[s] = setEin(einTyp(config.Source_Start_Sound[s]), v); markDirty(); }
static uint8_t luaGetVolume(uint8_t s)              { return (uint8_t)constrain(config.Volumen_Sound[s], 0, 200); }
static void    luaSetVolume(uint8_t s, uint8_t v)   { config.Volumen_Sound[s] = v; markDirty(); }
static uint8_t luaGetPlayMode(uint8_t s)            { return (uint8_t)constrain(config.Mode_Sound[s], 0, 2); }
static void    luaSetPlayMode(uint8_t s, uint8_t v) { config.Mode_Sound[s] = v; markDirty(); }
// v0.36: Lua "Neustart" (RC_Common rc_restart.h): speichert und startet 500 ms
// spaeter neu, ein eingeschaltetes WLAN bleibt an
static uint8_t luaGetRestart(uint8_t)            { return rcRestartPending() ? 1 : 0; }
static void    luaSetRestart(uint8_t, uint8_t v) { if (v) rcRestartRequest(); }
// "Test Sound" wirkt sofort und wird nicht gespeichert
static uint8_t luaGetTest(uint8_t s)                { return testSoundActive[s] ? 1 : 0; }
static void    luaSetTest(uint8_t s, uint8_t v)     { if (v == 1) Sound_on_web[s] = true; testSoundActive[s] = (v == 1); }

// ── Ordner "Sounds" (v0.14, gleich in allen Soundmodulen) ────────────────
// "Sound Nr" waehlt nur aus, welcher Sound gerade bearbeitet wird (nicht
// gespeichert, wie "Platz" bei der Sound-Zuordnung). Die Felder darunter
// lesen und schreiben den gewaehlten Sound. Das ELRS-Lua laedt nach einer
// Aenderung von "Sound Nr" die Zahlen-/Auswahlfelder im Ordner neu, darum
// ist "Name" eine Auswahl mit nur einem Eintrag statt eines Info-Felds.
static uint8_t luaSndSel = 1;   // 1..RCSOUND_NUM_SOUNDS
static char    luaSndNrOpts[4 * RCSOUND_NUM_SOUNDS + 4];
static uint8_t luaGetSndNr(uint8_t)                 { return luaSndSel - 1; }
static void    luaSetSndNr(uint8_t, uint8_t v)      { if (v < RCSOUND_NUM_SOUNDS) luaSndSel = v + 1; }
static void luaShowSndName(uint8_t, LuaView& v, char* buf) {
    // Name = zugeordnete Datei ohne ".wav" (das Mini hat keine eigenen Sound-Namen)
    const char* f = config.Sound_File[2 + luaSndSel];
    size_t n = strlen(f);
    if (n > 4 && strcasecmp(f + n - 4, ".wav") == 0) n -= 4;
    if (!n) snprintf(buf, LUA_VIEW_BUF, "(leer)");
    else    snprintf(buf, LUA_VIEW_BUF, "%.*s", (int)(n < 20 ? n : 20), f);
    v.text = buf;
    v.max  = 0;
    v.value = 0;
}
static uint8_t luaGetSelSource(uint8_t)             { return luaGetSource(luaSndSel); }
static void    luaSetSelSource(uint8_t, uint8_t v)  { luaSetSource(luaSndSel, v); }
static void    luaShowSelChannel(uint8_t, LuaView& v, char* b) { luaShowChannel(luaSndSel, v, b); }
static uint8_t luaGetSelChannel(uint8_t)            { return luaGetChannel(luaSndSel); }
static void    luaSetSelChannel(uint8_t, uint8_t v) { luaSetChannel(luaSndSel, v); }
static uint8_t luaGetSelVolume(uint8_t)             { return luaGetVolume(luaSndSel); }
static void    luaSetSelVolume(uint8_t, uint8_t v)  { luaSetVolume(luaSndSel, v); }
static uint8_t luaGetSelPlayMode(uint8_t)           { return luaGetPlayMode(luaSndSel); }
static void    luaSetSelPlayMode(uint8_t, uint8_t v){ luaSetPlayMode(luaSndSel, v); }
static uint8_t luaGetSelTest(uint8_t)               { return luaGetTest(luaSndSel); }
static void    luaSetSelTest(uint8_t, uint8_t v)    { luaSetTest(luaSndSel, v); }

// ── Ordner "Funk" (v0.14, wie Multiswitch v5.04), wirkt nach Neustart ────
static uint8_t luaGetFunkMode(uint8_t)            { return config.FunkMode; }
static void    luaSetFunkMode(uint8_t, uint8_t v) { config.FunkMode = v > 3 ? 3 : v; markDirty(); }   // v0.30: 3 = WM-Master
static uint8_t luaGetFunk(uint8_t i) {
    switch (i) {
        case 0: return config.Funk.id;
        case 1: return config.Funk.ch;
        case 2: return funkPwrIndex(config.Funk.pwr);
        case 3: return funkRateIndex(config.Funk.rateMs);
        default: return config.Funk.back ? 1 : 0;
    }
}
static void luaSetFunk(uint8_t i, uint8_t v) {
    switch (i) {
        case 0: config.Funk.id = v; break;
        case 1: config.Funk.ch = v; break;
        case 2: config.Funk.pwr = FUNK_PWR_VALUES[v < FUNK_PWR_COUNT ? v : FUNK_PWR_COUNT - 1]; break;
        case 3: config.Funk.rateMs = FUNK_RATE_VALUES[v < FUNK_RATE_COUNT ? v : FUNK_RATE_COUNT - 1]; break;
        default: config.Funk.back = (v != 0); break;
    }
    funkConfigClamp(config.Funk);
    markDirty();
}
static void luaShowFunkFolder(uint8_t, LuaView& v, char* buf) {
    if (!funk.active()) { v.name = "Funk (aus)"; return; }
    snprintf(buf, LUA_VIEW_BUF, "Funk (%s, %s)", funkRoleName(funk.role()),
             funk.connected() ? "verbunden" : "keine Verbindung");
    v.name = buf;
}
static void luaViewFunkSet(uint8_t, LuaView& v, char*)  { if (config.FunkMode == 0) v.hidden = true; }
static void luaViewFunkRate(uint8_t, LuaView& v, char*) { if (config.FunkMode != 1) v.hidden = true; }
// v0.30: beim WM-Master gilt die Bindephrase statt der Kennung, der Kanal ist nur der Startkanal der Suche
static void luaViewFunkId(uint8_t, LuaView& v, char*) {
    if (config.FunkMode == 0 || config.FunkMode == 3) v.hidden = true;
    else if (config.Funk.ownUidSet) v.name = "Kennung (Phrase gilt)";   // v0.31: Bindephrase statt Kennung
}
static void luaViewFunkCh(uint8_t, LuaView& v, char*) {
    if (config.FunkMode == 0) v.hidden = true;
    else if (config.FunkMode == 3) v.name = "Startkanal (Neustart)";
}
static void luaViewFunkBack(uint8_t, LuaView& v, char*) { if (config.FunkMode != 2 && config.FunkMode != 3) v.hidden = true; }
static void luaViewFunkInfo(uint8_t, LuaView& v, char* buf) {
    if (FunkMode_boot == 3 && !config.Funk.uidSet) { v.text = "Bindephrase fehlt (WebUI)"; return; }
    if (!funk.active()) { v.text = "Funk aus"; return; }
    if (funk.role() == FUNK_WM) {   // v0.30
        if (!funk.wmMasterFound()) { snprintf(buf, LUA_VIEW_BUF, "suche Master, K%u", (unsigned)funk.channel()); v.text = buf; return; }
        if (funk.wmSlot() == WM_NO_SLOT) { v.text = "melde an..."; return; }
        snprintf(buf, LUA_VIEW_BUF, "Platz %u K%u %s", (unsigned)funk.wmSlot() + 1, (unsigned)funk.channel(),
                 funk.wmChannelsValid() ? "ok" : "ELRS weg");
        v.text = buf;
        return;
    }
    if (funk.conflict()) { v.text = "2. Zentrale!"; return; }
    if (!funk.connected()) { v.text = "keine Gegenstelle"; return; }
    snprintf(buf, LUA_VIEW_BUF, "%u Gegenst. %.1f%% %ddBm",
             (unsigned)funk.partnerCount(), funk.worstLoss(), (int)funk.worstRssi());
    v.text = buf;
}

// ── Einstellungen ────────────────────────────────────────────────────────
static uint8_t luaGetModAdr(uint8_t)                { return (uint8_t)constrain(config.modul_adress, 0, 20); }
static void    luaSetModAdr(uint8_t, uint8_t v)     { config.modul_adress = v; crsf.setDeviceAddress(crsfAddrFromWM()); funk.setCrsfAddr(crsfAddrFromWM()); markDirty(); }
static uint8_t luaGetGroupAdr(uint8_t a)            { return (uint8_t)constrain(config.EK_Gruppen_Adresse[a], 0, 255); }
static void    luaSetGroupAdr(uint8_t a, uint8_t v) { config.EK_Gruppen_Adresse[a] = v; markDirty(); }
// Port B (arg 0) / Port C (arg 1) wirken erst nach einem Neustart
static uint8_t&  luaPortRole(uint8_t a)             { return a ? config.PortC_Role : config.PortB_Role; }
static uint32_t& luaPortBaud(uint8_t a)             { return a ? config.PortC_Baud : config.PortB_Baud; }
static uint8_t luaGetPortRole(uint8_t a)            { return uartRoleClamp(luaPortRole(a)); }
static void    luaSetPortRole(uint8_t a, uint8_t v) {
    if (v != luaPortRole(a)) {
        // Baudrate auf den Standard der Rolle vorbelegen (Aus/Raw: unveraendert)
        uint32_t def = uartRoleDefaultBaud(v);
        if (def != 0 && v != UROLE_RAW) luaPortBaud(a) = def;
    }
    luaPortRole(a) = v; markDirty();
    Serial.printf("!!! Port %c Rolle -> %s (wirkt erst nach Neustart) – NEUSTART ERFORDERLICH !!!\n",
                  a ? 'C' : 'B', uartRoleName(v));
}
static uint8_t luaGetPortBaud(uint8_t a)            { return uartBaudToIndex(luaPortBaud(a)); }
// v0.11: Baudrate nur bei aktivem Port sichtbar
static void    luaViewPortBaud(uint8_t a, LuaView& v, char*) { if (uartRoleClamp(luaPortRole(a)) == 0) v.hidden = true; }
#if !HAS_PORT_C
static void    luaHideAlways(uint8_t, LuaView& v, char*) { v.hidden = true; }   // C3: kein Port C
#endif
static void    luaSetPortBaud(uint8_t a, uint8_t v) {
    luaPortBaud(a) = uartBaudFromIndex(v); markDirty();
    Serial.printf("!!! Port %c Baudrate -> %u (wirkt erst nach Neustart) – NEUSTART ERFORDERLICH !!!\n",
                  a ? 'C' : 'B', (unsigned)luaPortBaud(a));
}
// 46 "WLAN jetzt" wirkt sofort und wird nicht gespeichert: der naechste
// Start haengt wieder von "WLAN dauerhaft an" bzw. der BOOT-Taste ab.
static uint8_t luaGetWifiNow(uint8_t)               { return WebServerManager::isApActive() ? 1 : 0; }
static void    luaSetWifiNow(uint8_t, uint8_t v)    { if (v) WebServerManager::enableAP(); else WebServerManager::disableAP(); }
static uint8_t luaGetWifiAuto(uint8_t)              { return config.WifiAutoEnable ? 1 : 0; }
static void    luaSetWifiAuto(uint8_t, uint8_t v)   { config.WifiAutoEnable = v; markDirty(); }
static uint8_t luaGetWifiTimeout(uint8_t)           { return (uint8_t)constrain(config.WifiAutoTimeoutSec, 5, 240); }
static void    luaSetWifiTimeout(uint8_t, uint8_t v){ config.WifiAutoTimeoutSec = v; markDirty(); }
// 49 wirkt erst ab dem naechsten Start (kein enableAP() aus dem Parameter-
// Handler heraus - WLAN-Start zur Laufzeit ist die fehleranfaelligste
// Operation, siehe V7)
static uint8_t luaGetWifiAlways(uint8_t)            { return config.WifiAlwaysOn ? 1 : 0; }
static void    luaSetWifiAlways(uint8_t, uint8_t v) { config.WifiAlwaysOn = v; markDirty(); }
static uint8_t luaGetLedRgb(uint8_t)                { return config.LedRgb ? 0 : 1; }   // v0.13
static void    luaSetLedRgb(uint8_t, uint8_t v)     { config.LedRgb = (v == 0); markDirty(); }
// v0.18: S.Port-Sensoren (RC_Common 1.6.0), wirken sofort
static uint8_t luaGetSportId(uint8_t a)             { uint8_t x = sportPollToIndex(config.sport_poll_id[a]); return x < SPORT_ID_COUNT ? x : 1; }
static void    luaSetSportId(uint8_t a, uint8_t v)  { config.sport_poll_id[a] = sportPollFromIndex(v); markDirty(); }
static uint8_t luaGetSportSrc(uint8_t)              { return config.sport_src; }
static void    luaSetSportSrc(uint8_t, uint8_t v)   { config.sport_src = sportSourceClamp(v); markDirty(); }
static void    luaViewSport(uint8_t, LuaView& v, char*) {
    bool on = uartRoleClamp(config.PortB_Role) == UROLE_SPORT;
#if HAS_PORT_C
    if (uartRoleClamp(config.PortC_Role) == UROLE_SPORT) on = true;
#endif
    if (!on) v.hidden = true;
}

// v0.21: Leckagesensor, Felder nur sichtbar, wenn der Port die Rolle Leck hat
// v0.34: je Port ein Fuehler, Felder nur bei Rolle Leck am jeweiligen Port
static bool leakRoleSelectedB() { return uartRoleClamp(config.PortB_Role) == UROLE_LECK; }
static bool leakRoleSelectedC() {
#if HAS_PORT_C
    return uartRoleClamp(config.PortC_Role) == UROLE_LECK;
#else
    return false;
#endif
}
static const LeakLuaHooks LEAK_HOOKS  = {&config.Leak,  markDirty, leakRoleSelectedB};
static const LeakLuaHooks LEAK2_HOOKS = {&config.Leak2, markDirty, leakRoleSelectedC};

// ── Sound-Zuordnung (v0.12, Felder 58-61) ───────────────────────────────
// "Platz" waehlt nur aus, welcher Platz gerade bearbeitet wird (nicht
// gespeichert). "Datei" zeigt die Dateien im Sound-Speicher als
// Auswahlliste: "(leer)", dann alle Dateien alphabetisch. Namen auf 12
// Zeichen gekuerzt. Die Reihenfolge haengt NICHT von der aktuellen Datei ab:
// das ELRS-Lua laedt nach dem Schreiben nur den Wert von "Datei" neu und
// behaelt die alte Liste, darum muss jede Datei auf ihrer Position bleiben
// (bis v1.13/v0.15/v7.26 stand die aktuelle Datei vorne, nach der Auswahl
// zeigte der Sender dann den alten Namen). Fehlt die aktuelle Datei oder
// passt sie nicht mehr in die Liste, steht sie ganz hinten. Die Dateien
// werden gemerkt (seit v0.32, siehe luaReadLib()); Anzeige und Schreiben
// rechnen mit derselben Liste. Neue Dateien erscheinen am Sender nach
// erneutem Oeffnen des Menues. Das ELRS-
// Lua laedt "Datei" und "Groesse" neu, wenn "Platz" geaendert wird.
static uint8_t luaMapSlot = 3;   // Sound 1
static char    luaSlotOpts[96];
static constexpr size_t LUA_FILE_OPTS_MAX = 200;   // RC_Common sendet hoechstens 256 Byte je Feld
static constexpr int    LUA_FILE_MAX      = 20;
static char    luaFileOpts[LUA_FILE_OPTS_MAX + 16];
static char    luaFileNames[LUA_FILE_MAX][SND_FILE_LEN];
static uint8_t luaFileCount = 0;   // ohne "(leer)"
static uint8_t luaFileCur   = 0;   // Position der aktuellen Datei, 0 = (leer)

static void luaShortName(const char* name, char* out, size_t outLen) {
    size_t nl = strlen(name);
    if (nl > 4 && strcasecmp(name + nl - 4, ".wav") == 0) nl -= 4;
    if (nl > 12) snprintf(out, outLen, "%.11s~", name);
    else         snprintf(out, outLen, "%.*s", (int)nl, name);
}

// v0.32: Die Dateiliste wird nur noch selten gelesen und gemerkt
// (luaLib*). Vorher las jedes Stueck (Chunk) der Auswahlliste und jedes
// Schreiben das Verzeichnis neu. Scheiterte eines dieser Lesevorgaenge
// (wenig Speicher bei WLAN, Speicher kurz belegt), war die Liste leer: der
// Sender bekam eine gemischte Liste, oder die Auswahl landete auf einer
// anderen Datei. Jetzt gilt:
//  - neu gelesen wird nur, wenn "Platz" geaendert wurde, beim ersten Stueck
//    einer Abfrage, wenn das letzte Lesen >= 2 s her ist (Menue neu
//    geoeffnet), und nie beim Schreiben;
//  - ein gescheitertes Lesen ersetzt die gemerkte Liste nie;
//  - alle Stuecke und das Schreiben rechnen mit derselben gemerkten Liste.
static constexpr uint32_t LUA_LIB_MAX_AGE_MS = 2000;
static bool     soundLuaInWrite = false;   // loop(): waehrend luaMenu.write() + Antwort
static char     luaLibNames[LUA_FILE_MAX][SND_FILE_LEN];   // erste Dateien, alphabetisch
static uint8_t  luaLibCount = 0;
static bool     luaLibValid = false;
static uint32_t luaLibMs    = 0;

static void luaReadLib() {
    static SoundFileInfo files[SND_LIST_MAX];
    bool ok = false;
    int n = soundListFiles(files, SND_LIST_MAX, &ok);
    if (ok) {
        luaLibCount = 0;
        for (int i = 0; i < n && luaLibCount < LUA_FILE_MAX; i++)
            snprintf(luaLibNames[luaLibCount++], SND_FILE_LEN, "%s", files[i].name);
        luaLibValid = true;
        luaLibMs    = millis();
    }
}

static void luaBuildFileList() {
    if (!luaLibValid ||
        (!soundLuaInWrite && crsf.getParamReadChunk() == 0 && millis() - luaLibMs >= LUA_LIB_MAX_AGE_MS))
        luaReadLib();
    const char* cur = config.Sound_File[luaMapSlot];
    luaFileCount = 0;
    luaFileCur   = 0;
    size_t len = snprintf(luaFileOpts, sizeof(luaFileOpts), "(leer)");
    // Platz fuer die aktuelle Datei freihalten, bis sie in der Liste steht,
    // damit sie notfalls hinten angehaengt werden kann
    char curShort[16] = "";
    if (cur[0]) luaShortName(cur, curShort, sizeof(curShort));
    auto add = [&](const char* name, bool reserve) -> bool {
        size_t needCnt = reserve ? 2 : 1;
        size_t needLen = reserve ? 1 + strlen(curShort) : 0;
        if (luaFileCount + needCnt > (size_t)LUA_FILE_MAX) return false;
        char shortName[16];
        luaShortName(name, shortName, sizeof(shortName));
        if (len + 1 + strlen(shortName) + needLen > LUA_FILE_OPTS_MAX) return false;
        len += snprintf(luaFileOpts + len, sizeof(luaFileOpts) - len, ";%s", shortName);
        snprintf(luaFileNames[luaFileCount++], SND_FILE_LEN, "%s", name);
        return true;
    };
    // Bei der ersten Datei, die nicht mehr passt, aufhoeren (keine Luecken,
    // sonst verschieben sich spaeter die Positionen)
    for (int i = 0; i < luaLibCount; i++) {
        bool isCur = cur[0] && strcasecmp(luaLibNames[i], cur) == 0;
        if (isCur && luaFileCur) continue;   // doppelt (Gross-/Kleinschreibung)
        if (!add(luaLibNames[i], cur[0] && !luaFileCur && !isCur)) break;
        if (isCur) luaFileCur = luaFileCount;
    }
    // aktuelle Datei fehlt auf dem Speicher oder passte nicht: ganz hinten
    if (cur[0] && !luaFileCur && add(cur, false)) luaFileCur = luaFileCount;
}
static uint8_t luaGetMapSlot(uint8_t)               { return luaMapSlot; }
static void    luaSetMapSlot(uint8_t, uint8_t v)    { if (v < SND_FILE_SLOTS) { luaMapSlot = v; luaLibValid = false; } }
static void luaViewMapFile(uint8_t, LuaView& v, char*) {
    luaBuildFileList();
    v.text = luaFileOpts;
    v.max  = luaFileCount;
    v.value = luaFileCur;
}
static uint8_t luaGetMapFile(uint8_t)               { return luaFileCur; }   // luaViewMapFile setzt den Wert
static void    luaSetMapFile(uint8_t, uint8_t v) {
    luaBuildFileList();
    if (v == 0) soundMapSet(luaMapSlot, "");
    else if (v <= luaFileCount) soundMapSet(luaMapSlot, luaFileNames[v - 1]);
    // Der Sender behaelt seine Liste und liest nur den Wert neu: die
    // gemerkte Liste gilt weiter, auch fuer die Abfrage gleich danach
    luaLibMs = millis();
}
static uint8_t luaGetZero(uint8_t)                  { return 0; }
static void luaShowMapSize(uint8_t, LuaView& v, char* buf) {
    const char* cur = config.Sound_File[luaMapSlot];
    uint32_t size = 0;
    if (!cur[0])                       snprintf(buf, LUA_VIEW_BUF, "-");
    else if (!soundFileSize(cur, size)) snprintf(buf, LUA_VIEW_BUF, "Datei fehlt");
    else                               snprintf(buf, LUA_VIEW_BUF, "%u KB", (unsigned)((size + 1023) / 1024));
    v.text = buf;
    v.max  = 0;
}

static void buildLuaMenu() {
    static const char* AUS_EIN = "Aus;Ein";
    LuaMenu& m = luaMenu;
    m.clear();
    m.folder(0, 0, "");
    m.info(1, 0, "Version", "")->view = luaShowVersion;

    m.folder(2, 0, "Motor")->view = luaShowMotorFolder;
    m.select(3, 2, "Motor Mode", "Eine Richtung;Zwei Richtungen", luaGetThrottleMode, luaSetThrottleMode);
    m.select(4, 2, "Motor EIN Modus", "Normal;Toggle", luaGetToggle, luaSetToggle);
    m.select(5, 2, "Quelle Motor", EIN_SEL_STR, luaGetSource, luaSetSource, 0);
    m.u8(6, 2, "Kanal Nr EIN", 1, 16, "", luaGetChannel, luaSetChannel, 0)->view = luaShowChannel;
    m.select(7, 2, "Quelle Speed", "BUS Kanal;Deaktiviert", luaGetSpdSrc, luaSetSpdSrc);
    m.u8(8, 2, "Kanal Nr Speed", 1, 16, "", luaGetSpdChannel, luaSetSpdChannel)->view = luaShowSpdChannel;
    m.u8(9, 2, "Volumen Motor", 0, 200, "", luaGetVolume, luaSetVolume, 0);
    m.u8(10, 2, "Drehzahl min %", 0, 200, "%", luaGetMinSpeed, luaSetMinSpeed);
    m.u8(11, 2, "Drehzahl max /2", 50, 255, "%", luaGetMaxSpeed, luaSetMaxSpeed);
    m.u8(12, 2, "Motor aus Standgas", 0, 60, "s", luaGetShutdown, luaSetShutdown);
    m.u8(13, 2, "Motor Rampe %/s", 0, 50, "", luaGetRamp, luaSetRamp);
    m.u8(14, 2, "Standgas Totband", 0, 50, "%", luaGetDeadBand, luaSetDeadBand);

    // v0.14: ein Ordner "Sounds" mit Auswahl "Sound Nr"
    {
        size_t len = 0;
        luaSndNrOpts[0] = '\0';
        for (int i = 1; i <= RCSOUND_NUM_SOUNDS; i++)
            len += snprintf(luaSndNrOpts + len, sizeof(luaSndNrOpts) - len, "%s%d", i > 1 ? ";" : "", i);
    }
    const uint8_t S = SOUNDS_FI;
    m.folder(S, 0, "Sounds");
    m.select(S + 1, S, "Sound Nr", luaSndNrOpts, luaGetSndNr, luaSetSndNr);
    m.select(S + 2, S, "Name", "-", luaGetZero, nullptr)->view = luaShowSndName;
    m.select(S + 3, S, "Quelle", EIN_SEL_STR, luaGetSelSource, luaSetSelSource);
    m.u8(S + 4, S, "Kanal Nr", 1, 16, "", luaGetSelChannel, luaSetSelChannel)->view = luaShowSelChannel;
    m.u8(S + 5, S, "Volumen", 0, 200, "", luaGetSelVolume, luaSetSelVolume);
    m.select(S + 6, S, "Wiedergabe Mode", "Normal;Loop;Tippbetrieb", luaGetSelPlayMode, luaSetSelPlayMode);
    m.select(S + 7, S, "Test Sound", AUS_EIN, luaGetSelTest, luaSetSelTest);

    const uint8_t E = SETTINGS_FI;
    m.folder(E, 0, "Einstellungen")->view = luaShowSettingsFolder;
    m.u8(E + 1, E, "Modul Adresse", 0, 20, "", luaGetModAdr, luaSetModAdr);
    m.u8(E + 2, E, "Gruppenadr. 1 (255=aus)", 0, 255, "", luaGetGroupAdr, luaSetGroupAdr, 0);
    m.u8(E + 3, E, "Gruppenadr. 2 (255=aus)", 0, 255, "", luaGetGroupAdr, luaSetGroupAdr, 1);
    m.select(E + 4, E, "Port B Rolle", uartRoleOptions(), luaGetPortRole, luaSetPortRole, 0);
    m.select(E + 5, E, "Port B Baudrate", uartBaudOptions(), luaGetPortBaud, luaSetPortBaud, 0)->view = luaViewPortBaud;
#if HAS_PORT_C
    m.select(E + 6, E, "Port C Rolle", uartRoleOptions(), luaGetPortRole, luaSetPortRole, 1);
    m.select(E + 7, E, "Port C Baudrate", uartBaudOptions(), luaGetPortBaud, luaSetPortBaud, 1)->view = luaViewPortBaud;
#else
    // ESP32-C3: kein Port C. Felder bleiben ausgeblendet, damit die
    // Feldnummern ohne Luecke bleiben.
    m.info(E + 6, E, "Port C", "nicht vorhanden (C3)")->view = luaHideAlways;
    m.info(E + 7, E, "Port C Baudrate", "-")->view = luaHideAlways;
#endif
    m.select(E + 8, E, "WLAN jetzt", AUS_EIN, luaGetWifiNow, luaSetWifiNow);
    m.select(E + 9, E, "Auto-WLAN bei Signalverlust", AUS_EIN, luaGetWifiAuto, luaSetWifiAuto);
    m.u8(E + 10, E, "Auto-WLAN Timeout (s)", 5, 240, "", luaGetWifiTimeout, luaSetWifiTimeout);
    m.select(E + 11, E, "WLAN dauerhaft an", AUS_EIN, luaGetWifiAlways, luaSetWifiAlways);
    m.info(E + 12, E, "Sound-Speicher", "Flash");
    m.select(E + 13, E, "LED Farbfolge", "RGB (S3-Zero);GRB", luaGetLedRgb, luaSetLedRgb);   // v0.13
    m.info(DEVNAME_FI, 0, "Geraetename", "")->view = luaShowDeviceName;

    static const char* MEM_NAMES[4] = {"Firmware", "Sounds", "RAM frei", "PSRAM frei"};
    m.folder(MEMORY_FI, 0, "Speicher");
    for (uint8_t a = 0; a < 4; a++) {
        LuaItem* it = m.info(MEMORY_FI + 1 + a, MEMORY_FI, MEM_NAMES[a], "");
        it->arg = a; it->view = luaShowMemory;
    }

    // v0.12: Sound-Zuordnung
    {
        size_t len = 0;
        luaSlotOpts[0] = '\0';
        for (int i = 0; i < SND_FILE_SLOTS; i++)
            len += snprintf(luaSlotOpts + len, sizeof(luaSlotOpts) - len, "%s%s",
                            i ? ";" : "", soundMapSlotLabel(i).c_str());
    }
    m.folder(SOUNDMAP_FI, 0, "Sound-Zuordnung");
    m.select(SOUNDMAP_FI + 1, SOUNDMAP_FI, "Platz", luaSlotOpts, luaGetMapSlot, luaSetMapSlot);
    m.select(SOUNDMAP_FI + 2, SOUNDMAP_FI, "Datei", "(leer)", luaGetMapFile, luaSetMapFile)->view = luaViewMapFile;
    // Groesse als Auswahl mit nur einem Eintrag statt Info-Feld: das ELRS-Lua
    // laedt nach einer Aenderung von "Platz" nur Zahlen-/Auswahlfelder neu.
    m.select(SOUNDMAP_FI + 3, SOUNDMAP_FI, "Groesse", "-", luaGetZero, nullptr)->view = luaShowMapSize;

    // v0.14: Funk (ESP-NOW), gleich wie Multiswitch v5.04
    const uint8_t F = FUNK_FI;
    m.folder(F, 0, "Funk")->view = luaShowFunkFolder;
    m.select(F + 1, F, "Betrieb (Neustart)", "Kabel;Kabel + Funk (Zentrale);Funk (Teilnehmer);Funk (WM-Master)", luaGetFunkMode, luaSetFunkMode);
    m.u8(F + 2, F, "Kennung (Neustart)", 1, 255, "", luaGetFunk, luaSetFunk, 0)->view = luaViewFunkId;
    m.u8(F + 3, F, "Kanal (Neustart)", 1, 13, "", luaGetFunk, luaSetFunk, 1)->view = luaViewFunkCh;
    m.select(F + 4, F, "Leistung (Neustart)", FUNK_PWR_OPTIONS, luaGetFunk, luaSetFunk, 2)->view = luaViewFunkSet;
    m.select(F + 5, F, "Kanaele alle (Neustart)", FUNK_RATE_OPTIONS, luaGetFunk, luaSetFunk, 3)->view = luaViewFunkRate;
    m.select(F + 6, F, "Rueckkanal (Neustart)", "Aus;An", luaGetFunk, luaSetFunk, 4)->view = luaViewFunkBack;
    m.info(F + 7, F, "Verbindung", "")->view = luaViewFunkInfo;
    // v0.18: LiPo-Sensoren im Ordner Einstellungen (hinter Port B/C)
    m.select(LIPO_FI,     E, "LiPo Sensor 1", sportPollOptions(), luaGetSportId, luaSetSportId, 0)->view = luaViewSport;
    m.select(LIPO_FI + 1, E, "LiPo Sensor 2", sportPollOptions(), luaGetSportId, luaSetSportId, 1)->view = luaViewSport;
    m.select(LIPO_FI + 2, E, "LiPo Quelle", sportSourceOptions(), luaGetSportSrc, luaSetSportSrc)->view = luaViewSport;
    static_assert(FUNK_FI + 7 + 1 == LIPO_FI, "LiPo-Felder direkt hinter Funk");
    // v0.19: Werkseinstellung (RC_Common factory_reset, gleich in allen Modulen)
    factoryLuaAdd(m, FACTORY_FI);
    static_assert(LIPO_FI + 2 + 1 == FACTORY_FI, "Werkseinstellung direkt hinter LiPo");
    static_assert(FACTORY_FI + 3 + 1 == LEAK_FI, "Leck direkt hinter Werkseinstellung");
    // v0.21: Leckagesensor (RC_Common leak_sensor, gleich in allen Modulen)
    leakLuaAdd(m, LEAK_FI, E, &LEAK_HOOKS, 0, 'B');
    leakLuaAdd(m, LEAK2_FI, E, &LEAK2_HOOKS, 1, 'C');   // v0.34: zweiter Fuehler an Port C
    // v0.36: Neustart (wie CRSF-Router), wirkt 500 ms nach der Antwort
    m.select(RESTART_FI, 0, "Neustart", "Nein;Jetzt", luaGetRestart, luaSetRestart);
    static_assert(LEAK_FI + LEAK_LUA_FIELDS == LEAK2_FI && LEAK2_FI + LEAK_LUA_FIELDS == RESTART_FI && RESTART_FI == CRSF_PARAM_COUNT, "CRSF-Feld-IDs passen nicht zu buildLuaMenu()");
}

// v0.36: einheitlicher Neustart (RC_Common rc_restart.h): offene Einstellungen
// speichern (auch beim Firmware-Update, vorher gingen Aenderungen der letzten
// 0,5 s verloren), Sounds weich ausblenden; war der WLAN-AP an, ist er danach
// sofort wieder an.
static void restartQuiet() { I2SAudio.FadeAllSounds(); delay(150); }
static bool restartApActive() { return WebServerManager::isApActive(); }
static const RcRestartConfig RESTART_CFG = {saveConfig, restartQuiet, restartApActive};

// WLAN-Taste: wartet nach dem Start WIFI_BUTTON_WINDOW_MS auf einen
// Druck der BOOT-Taste (GPIO0) und laesst dabei die RGB-LED blau blinken.
// Laeuft nur, wenn "WLAN dauerhaft an" AUS ist, und vor dem Reservieren
// der Sound-Puffer, damit der AP auf einem freien Heap startet. Wer BOOT
// schon beim Einschalten haelt, landet im Flash-Modus des ROM.
// Blaues Blinken im WLAN-Fenster (RC_Common, StatusLed::showBootWindow).
// Einfache LED (falls das C3-Board keine RGB-LED hat): blinkt in ihrer Farbe.
static bool waitForWifiButton() {
    Serial.printf("WLAN-Taste: %u s lang BOOT druecken = WLAN an\n",
                  (unsigned)(WIFI_BUTTON_WINDOW_MS / 1000));
    bool pressed = false;
    unsigned long start = millis();
    while (millis() - start < WIFI_BUTTON_WINDOW_MS) {
        if (digitalRead(PIN_BOOT_BUTTON) == LOW) {
            delay(30);   // entprellen
            if (digitalRead(PIN_BOOT_BUTTON) == LOW) { pressed = true; break; }
        }
        statusLed.showBootWindow(millis() - start);
        delay(10);
    }
    statusLed.writeRgb(0, 0, 0);
    return pressed;
}

// v0.13: BOOT-Taste im Betrieb halten und loslassen (wie Router und
// Schaltmodule), ausgewertet beim Loslassen (RC_Common FactoryButton):
//   2-5 s   = WLAN an/aus (LED blau)
//   10-15 s = Werkseinstellung (LED blinkt rot, ab 10 s Dauer-Rot)
//   > 15 s  = abgebrochen (LED aus)
// Erst scharf, nachdem die Taste nach dem Start einmal losgelassen war.
static FactoryButton bootBtn;   // v0.19

static void checkWifiButton(unsigned long now) {
    uint8_t ev = bootBtn.update(digitalRead(PIN_BOOT_BUTTON) == LOW, now);
    if (ev == FBTN_EV_WIFI) {
        if (WebServerManager::isApActive()) {
            Serial.println("BOOT-Taste: WLAN aus");
            WebServerManager::disableAP();
        } else {
            Serial.println("BOOT-Taste: WLAN an");
            WebServerManager::enableAP();
        }
    } else if (ev == FBTN_EV_RESET) {
        Serial.println("BOOT-Taste: Werkseinstellung");
        rcFactoryRequest(RC_FACTORY_RESET);
    }
}

// v0.19: Sound-Dateien loeschen (Haken "Auch alle Sound-Dateien loeschen"
// bzw. Lua "Sounds mitloeschen"). Nur WAV-Dateien im Wurzelordner, die
// Backups unter /backup bleiben.
static void soundWipeFiles() {
    static SoundFileInfo files[SND_LIST_MAX];
    int n = soundListFiles(files, SND_LIST_MAX);
    for (int i = 0; i < n; i++) {
        soundMapCloseUsers(files[i].name);
        soundFS().remove(String("/") + files[i].name);
    }
    Serial.printf("Werkseinstellung: %d Sound-Dateien geloescht\n", n);
}
static const char* const FACTORY_NS[] = {"soundmini"};
static const RcFactoryConfig FACTORY_CFG = {FACTORY_NS, 1, nullptr, 0, "Sound-Mini", true, soundWipeFiles};

// ======== Setup ======================================================
void setup() {
    Serial.begin(115200);
    loadConfig();

    strncpy(ssid,    config.WiFi_SSID,    sizeof(ssid)-1);    ssid[sizeof(ssid)-1]='\0';
    strncpy(password,config.WiFi_Password,sizeof(password)-1); password[sizeof(password)-1]='\0';

    // Port A: CRSF, v0.14 wahlweise mit Funk. Der Funk startet hier, also
    // vor dem WLAN-AP und vor den Sound-Puffern (freier Heap).
    FunkMode_boot = config.FunkMode;
    // v0.33: WM-Master ohne Bindephrase -> kein Funk (spart ~47 KB), CRSF ueber
    // Port A, damit Lua und WebUI erreichbar bleiben (wie Sound-Basis v7.52)
    const bool wmOhnePhrase = (FunkMode_boot == 3 && !config.Funk.uidSet);
    if (wmOhnePhrase) Serial.println("WM-Master ohne Bindephrase: Funk aus, CRSF ueber Kabel (Bindephrase im WebUI eintragen)");
    if (FunkMode_boot == 2 || (FunkMode_boot == 3 && !wmOhnePhrase)) {
        // Teilnehmer: CRSF nur aus dem Funk, Port A bleibt frei.
        // v0.30: 3 = Teilnehmer am ESP-NOW-Master von Wilhelm Meier (Bindephrase im WebUI)
        if (!funk.begin(FunkMode_boot == 3 ? FUNK_WM : FUNK_TEILNEHMER, config.Funk, config.Device_Name, crsfAddrFromWM()))
            Serial.println("Funk nicht gestartet (WM-Master: Bindephrase im WebUI eintragen)");
        crsf.attach_stream(&funk);
        crsf.setDeviceAddress(crsfAddrFromWM());
        Serial.printf("CRSF aus Funk (Teilnehmer)  Geraeteadresse 0x%02X\n", crsfAddrFromWM());
    } else {
        crsf.init_crsf(PORTA_SERIAL, PIN_CRSF_RX, PIN_CRSF_TX);
        crsf.setDeviceAddress(crsfAddrFromWM());   // eindeutige CRSF-Adresse aus WM-Adresse
        if (FunkMode_boot == 1 && funk.begin(FUNK_ZENTRALE, config.Funk, config.Device_Name, crsfAddrFromWM()))
            crsf.attach_funk_stream(&funk);        // Zentrale: Funk als Router-Port D
        Serial.printf("CRSF (RX=%d, TX=%d)  Geraeteadresse 0x%02X  Slot %d\n",
                      PIN_CRSF_RX, PIN_CRSF_TX, crsfAddrFromWM(),
                      (uint8_t)constrain(config.modul_adress,0,15) * 2);
    }

    pinMode(PIN_BOOT_BUTTON, INPUT_PULLUP);
    statusLed.begin(PIN_STATUS_LED, STATUS_LED_WS2812, 40, STATUS_LED_ACTIVE_HIGH);
    statusLed.setRgbOrder(config.LedRgb);   // v0.13
    pinMode(PIN_MAX_GAIN, INPUT);   // GAIN offen = 9 dB

    soundStoreBegin();
    rcFactoryBegin(FACTORY_CFG);   // v0.19
    rcRestartBegin(RESTART_CFG);   // v0.36: liest den WLAN-Merker vom letzten Neustart
    soundMapApplyAll();   // v0.12: Dateinamen je Platz aus der Konfiguration
    LoadFiles();

    // begin() registriert nur die HTTP-Routen und merkt sich SSID/Passwort.
    // Das Einschalten von AP + Webserver passiert getrennt ueber enableAP().
    WebServerManager::begin(ssid, password);

    if (config.WifiAlwaysOn) {
        Serial.println("WLAN dauerhaft aktiv (config.WifiAlwaysOn) - schalte AP ein...");
        WebServerManager::enableAP();
    } else if (rcRestartKeepAp()) {   // v0.36: gewollter Neustart mit WLAN an
        WebServerManager::enableAP();
    } else if (waitForWifiButton()) {
        Serial.println("AP Modus (BOOT-Taste nach dem Start gedrueckt)...");
        WebServerManager::enableAP();
    }

    // SD-Lese-Task und Sample-Puffer erst NACH dem WLAN-AP-Start, damit
    // WiFi.softAP() auf einem moeglichst freien Heap laeuft (siehe
    // XT_I2S_Audio.h).
    I2SAudio.StartSdReaderTask();
    AllocateSoundBuffers();

    PortB_Role_boot         = config.PortB_Role;
    PortB_Baud_boot         = config.PortB_Baud;
    PortC_Role_boot         = config.PortC_Role;
    PortC_Baud_boot         = config.PortC_Baud;
    snprintf(versionString, sizeof(versionString), "%d.%02d", Version/100, Version%100);
    saveConfig();

    // Port B und Port C starten ueber RC_Common (uart_ports.h): CRSF =
    // Router der Modulkette, S.Port = LiPo-Sensoren, GPS, Raw = UART offen.
    // S.Port/GPS/Raw doppelt gewaehlt -> Port C bleibt aus.
    sportLipoUsePollIds(config.sport_poll_id);
    sportLipoUseSourceIndex(&config.sport_src);   // v0.18
    leakUseConfig(&config.Leak, 0);               // v0.21: Leckagesensor Port B
    leakUseConfig(&config.Leak2, 1);              // v0.34: Leckagesensor Port C
    uartPorts[0].role = PortB_Role_boot; uartPorts[0].baud = PortB_Baud_boot;
    uartPorts[1].role = PortC_Role_boot; uartPorts[1].baud = PortC_Baud_boot;
    uartPortsBegin(uartPorts, 2, crsf, true);
    PortC_Duplicate_boot = uartPorts[1].duplicate;

    buildLuaMenu();
    Serial.printf("RC_Common %s, Lua-Menue %u Felder\n", RC_COMMON_VERSION, (unsigned)luaMenu.size());
    Serial.printf("Soundmodul Mini %s (" BOARD_NAME ")\n", versionString);
}

// Auto-WLAN-Failsafe: schaltet das WLAN ein, wenn eine Zeit lang kein
// gueltiges CRSF-Signal anliegt (z.B. Modell auf der Werkbank, Sender aus).
// Schaltet NUR EIN, nie automatisch wieder aus - sonst wuerde eine laufende
// Konfiguration/ein OTA-Update abbrechen, sobald kurz wieder Signal kommt.
// Mit "WLAN dauerhaft an" ist der AP schon beim Booten an, dann greift diese
// Funktion nicht.
static WifiFailsafe wifiFailsafe;   // RC_Common, gleiche Logik in allen Modulen

void wifiFailsafeCheck() {
    if (wifiFailsafe.check(millis(), config.WifiAlwaysOn, config.WifiAutoEnable,
                           config.WifiAutoTimeoutSec, BUS_OK, WebServerManager::isApActive())) {
        Serial.printf("Auto-WLAN-Failsafe: %u s ohne gueltiges RC-Signal - schalte WLAN ein.\n",
                      (unsigned)config.WifiAutoTimeoutSec);
        WebServerManager::enableAP();
    }
}

// Status-LED (RC_Common 1.4.0, gleiches Schema in allen Modulen):
// gruen langsam = RC-Signal OK, rot schnell = Frames, aber Failsafe /
// kein RC-Link, rot Aufblitzen = kein CRSF an Port A, blau Doppelblitz =
// Adresskonflikt, gelb Doppelblitz = Port C mit doppelter Rolle,
// violett statt gruen/rot = WLAN an.
static void updateLed() {
    unsigned long now = millis();
    const LinkStatistics& ls = crsf.getLinkStatistics();
    StatusLedInput in = {};
    bool dup = crsf.isDuplicateAddress() || funk.dupAddr();
    // v0.14: zweite Funk-Zentrale = gelber Doppelblitz (sonstiger Fehler)
    in.configError   = dup || PortC_Duplicate_boot || funk.conflict();
    in.crsf          = true;
    in.busOk         = BUS_OK;
    in.lastRcFrameMs = crsf.getLastRcFrameMs();
    in.linkStatsMs   = ls.lastUpdate;
    in.uplinkLQ      = ls.uplinkLQ;
    statusLed.setRgbOrder(config.LedRgb);
    uint8_t r, g, b;   // v0.19: BOOT-Taste gehalten -> blau / rot blinkend / rot
    if (factoryButtonLook(bootBtn.phase(now), now, true, r, g, b)) { statusLed.writeRgb(r, g, b); return; }
    statusLed.update(statusLedMode(in, now), now, dup, WebServerManager::isApActive());
}

// ======== Loop =======================================================
void loop() {
    currentTime = millis();
    rcFactoryLoop();   // v0.19: Werkseinstellung/Rueckholen, startet danach neu
    rcRestartLoop();   // v0.36: Neustart aus Web/Lua, 500 ms nach der Antwort
    if (WebServerManager::isApActive()) WebServerManager::Webpage();

    // Port B/C: S.Port und GPS einlesen (RC_Common, ohne aktive Rolle ohne Wirkung)
    uartPortsUpdate();

    // Port A: CRSF (v0.14: Funk vor read_packets())
    funk.loop();
    crsf.read_packets(0);
    crsf.route_packets();   // Modulkette Port A <-> Port B/C (nur bei Rolle CRSF aktiv)
    for (int i=0;i<16;i++) channel_output[i]=crsf.get_crfs_channels(i);
    // BUS_OK haengt daran, ob gerade ein gueltiger CRSF-Frame geparst wurde
    // (Zaehler validFrames), nicht an einem Kanalwert.
    static uint32_t lastValidFrameCount = 0;
    uint32_t vf = crsf.getValidFrames();
    if (vf != lastValidFrameCount) { lastValidFrameCount = vf; BUS_OK = true; lastCrsfPacket = millis(); }
    checkCrsfTimeout();

    // Alle 100 ms Zellspannungen (S.Port) und GPS als CRSF-Telemetrie, kein
    // Batterie-Frame (0x08) - sonst wuerde die RxBt des Empfaengers
    // ueberschrieben.
    uartPortsTelemetry(crsf);
    updateLed();
    checkWifiButton(currentTime);   // v0.13
    if(crsf.getDeviceInfoReplyPending() && (millis() - crsf.getPingTime() >= crsfSlotDelayMs())){
        // Erst im eigenen Zeit-Slot auf den Broadcast-Ping antworten.
        crsf.setDeviceInfoReplyPending(false);
        char dn[24]; snprintf(dn,sizeof(dn),"%s@%d",config.Device_Name,config.modul_adress);
        // Firmware-Version als "Parameter Version Number", damit Konfiguratoren
        // eine geaenderte Parameterstruktur neu einlesen.
        crsf.send_device_info(dn,luaMenu.maxId(),(uint8_t)(Version & 0xFF));
    }
    if(crsf.getDeviceReadReplyPending()){
        uint8_t pi=crsf.getParamReadIndex();
        crsf.setDeviceReadReplyPending(false);
        luaMenu.send(crsf,pi);
    }
    if(crsf.getDeviceWriteReplyPending()){
        uint8_t wi=crsf.getParamWriteIndex(),wv=crsf.getParamWriteValue();
        crsf.setDeviceWriteReplyPending(false);
        soundLuaInWrite=true; luaMenu.write(wi,wv); luaMenu.send(crsf,wi); soundLuaInWrite=false;   // v0.32
    }
    if(crsf.getDeviceCommandReplyPending()){
        crsf.setDeviceCommandReplyPending(false);
        einkanalFunctionCRSF();
    }

    // NVS-Speicher: 500 ms nach der letzten Aenderung schreiben, und nicht
    // waehrend des Cooldowns nach einer Schreibaktivitaet im Flash (Brownout-Schutz,
    // siehe WebServerManager::fsActivityCooldownActive()). Einzige Stelle, an
    // der im Betrieb gespeichert wird.
    if(configDirty&&(millis()-configDirtyMs)>=500UL&&!WebServerManager::fsActivityCooldownActive())
        saveConfigForce();

    wifiFailsafeCheck();

    Config();
    if(currentTime<5000) return;
    for(uint8_t i=1;i<=RCSOUND_NUM_SOUNDS;i++) handleSound(i,Sounds[i]);

    // Motor Toggle
    if(Sound_on[0]&&!Sound_on_Motor_state&&config.engine_on_toggle){Sound_on_Motor=!Sound_on_Motor;Sound_on_Motor_state=true;}
    else if(!Sound_on[0]&&Sound_on_Motor_state&&config.engine_on_toggle) Sound_on_Motor_state=false;
    else if(!config.engine_on_toggle) Sound_on_Motor=Sound_on[0];

    bool mw=Sound_on_Motor||Sound_on_web[0];
    if((mw&&!engine_break&&!Sound_play[0])||(throttle>0&&engine_break&&!Sound_play[0])||(throttle>0&&Sound_play[0])){Sound_play[0]=true;shutdown_timer=millis();}
    if(!mw){Sound_play[0]=false;engine_break=false;}
    if(config.shutdowndelay>0&&Sound_play[0]&&(millis()-shutdown_timer)>((unsigned long)config.shutdowndelay*1000UL)){Sound_play[0]=false;engine_break=true;}

    switch(engine_State){
        case OFF:    if(Sound_play[0]){Sound_start.Volume=config.Volumen_Sound[0];I2SAudio.Play(&Sound_start);engine_State=STARTING;} break;
        case STARTING: if(!Sound_start.Playing){throttle=0;last_throttle=0;Sound_loop.RepeatForever=true;Sound_loop.Volume=config.Volumen_Sound[0];I2SAudio.Play(&Sound_loop);engine_State=RUNNING;} break;
        case RUNNING:  Sound_loop.Volume=config.Volumen_Sound[0]; if(!Sound_play[0]){throttle=0;if(last_throttle==0){Sound_loop.RepeatForever=false;I2SAudio.StopFade(&Sound_loop);engine_State=STOPPING;}} break;
        case STOPPING: if(!Sound_loop.Playing){Sound_shut.Volume=config.Volumen_Sound[0];I2SAudio.Play(&Sound_shut);engine_State=OFF;} break;
    }
    throttle=ramp_throttle(throttle);
    if(config.Min_Speed_Sound_0!=config.Max_Speed_Sound_0)
        Sound_loop.Speed=floatMap(throttle,0,100,config.Min_Speed_Sound_0,config.Max_Speed_Sound_0)/100.0f;
}

// ======== Sound ======================================================
void handleSound(uint8_t idx, XT_Wav_Class* snd) {
    if(!snd)return;
    if(Sound_on[idx]||Sound_on_web[idx]){
        snd->Volume=config.Volumen_Sound[idx];
        if(!Sound_play[idx]){Sound_play[idx]=true;snd->LoadWavFile();if(config.Mode_Sound[idx]==1)snd->RepeatForever=true;I2SAudio.Play(snd);Sound_on_web[idx]=false;}
    }else{
        snd->RepeatForever=false;
        // Lautstaerke auch waehrend des Nachspielens aktualisieren (z.B.
        // Web-Testbutton, der Sound_on_web sofort wieder zuruecksetzt).
        if(Sound_play[idx]) snd->Volume=config.Volumen_Sound[idx];
        if(config.Mode_Sound[idx]==2&&Sound_play[idx])I2SAudio.StopFade(snd); // v0.23: weich ausblenden
        // testSoundActive (Lua "Test Sound") zuruecksetzen, sobald die
        // Wiedergabe endet. Im Loop-Mode bleibt "Ein" bewusst stehen.
        if(!snd->Playing&&Sound_play[idx]){snd->UnLoadWavFile();Sound_play[idx]=false;testSoundActive[idx]=false;}
    }
}

// ======== Config: Quellen auswerten ==================================
void Config() {
    for (int x=0; x<RCSOUND_NUM_SLOTS; x++) {
        int src = config.Source_Start_Sound[x];
        if      (src>=0   && src<=15)  Sound_on[x] = BUS_OK && (channel_output[src] < 624);
        else if (src>=20  && src<=35)  Sound_on[x] = BUS_OK && (channel_output[src-20] > 1424);
        else if (src>=70  && src<=77)  Sound_on[x] = BUS_OK && bitRead(einkanal_Data, src-70);
        else if (src>=80  && src<=95) {
            // "MKan": 16 Einzelkanaele aus 2 CRSF-Gruppenadressen (je 8
            // Schalter). nr 0..15 -> Gruppe = nr/8, Bit = nr%8.
            uint8_t nr = (uint8_t)(src - 80);
            Sound_on[x] = BUS_OK && bitRead(einkanal_Flat16, nr);
        }
        else if (src==200)             Sound_on[x] = true;
        else                           Sound_on[x] = false;
    }

    // Motor Speed
    int spd = config.Source_Speed_Sound_0;
    if (spdActive(spd)) throttle = map(channel_output[spd], 82, 1900, 0, 100);
    else                throttle = 0;
    throttle = constrain(throttle, 0, 100);

    if (config.throttle_mode) {
        if      (throttle > 50+config.throttle_dead_band) throttle=map((long)throttle,50+config.throttle_dead_band,100,0,100);
        else if (throttle < 50-config.throttle_dead_band) throttle=map((long)throttle,50-config.throttle_dead_band,0,0,100);
        else throttle=0;
    } else {
        throttle=(throttle>config.throttle_dead_band)?map((long)throttle,config.throttle_dead_band,100,0,100):0;
    }
    throttle = constrain(throttle, 0, 100);
}

// ======== Hilfsfunktionen ============================================
float floatMap(float x,float a,float b,float c,float d){if(b==a)return c;return(x-a)*(d-c)/(b-a)+c;}
// max_files NICHT erhoehen (Erfahrung aus V7, v7.07..v7.10): ein groesserer
// Wert belegt beim Mounten dauerhaft einen grossen DRAM-Block und laesst den
// WLAN-Start an Fragmentierung scheitern. Der Deskriptor-Engpass wird beim
// Upload durch Freigeben ungenutzter Handles geloest (WebServerManager.cpp).
void LoadFiles(){Sound_loop.LoadWavFile();Sound_shut.LoadWavFile();Sound_start.LoadWavFile();}

// Holt die Sample-Puffer ALLER Sound-Objekte vom Heap - aufgerufen aus
// setup() NACH dem WLAN-AP-Start (siehe XT_I2S_Audio.h).
void AllocateSoundBuffers(){
    Sound_loop.AllocateBuffers();
    Sound_shut.AllocateBuffers();
    Sound_start.AllocateBuffers();
    for (int i = 1; i < RCSOUND_NUM_SLOTS; i++) {
        if (Sounds[i]) Sounds[i]->AllocateBuffers();
    }
}

float ramp_throttle(float tn){
    unsigned long rt=currentTime-previousTime_ramp; previousTime_ramp=currentTime;
    if(rt>1000)rt=1000; float step=(config.throttle_ramp/1000.0f)*(float)rt;
    if(tn>last_throttle){float s=last_throttle+step;tn=(s<tn)?s:tn;}
    else{float s=last_throttle-step;tn=(s>tn)?s:tn;}
    last_throttle=tn; return tn;
}

// ======== Einkanal CRSF ==============================================
// Jede eingehende Schalter-Adresse wird gegen die eigene Adresse
// (config.modul_adress, Quelltyp 70-77) UND gegen die 2 Gruppenadressen
// (config.EK_Gruppen_Adresse[], Quelltyp "MKan" 80-95) geprueft.
static void updateGroupFromAddress(uint8_t addr, uint8_t bits){
    for(uint8_t g=0; g<RCSOUND_NUM_GROUPS; g++){
        if(config.EK_Gruppen_Adresse[g]!=255 && addr==(uint8_t)config.EK_Gruppen_Adresse[g]){
            einkanal_Gruppe[g]=bits;
        }
    }
    // Bewusst per Hand (2 Gruppen -> 16 Bit); eine Aenderung von
    // RCSOUND_NUM_GROUPS muss diese Zeile mitziehen.
    einkanal_Flat16 = (uint32_t)einkanal_Gruppe[0]
                     | ((uint32_t)einkanal_Gruppe[1] << 8);
}
void einkanalFunctionCRSF(){
    uint8_t wmc=crsf.get_cmd_buffer(5),cmd=crsf.get_cmd_buffer(6);
    if(wmc!=Multiswitch)return;
    switch(cmd){
        // MWset4: 8 Schalter, 2 Bit/Schalter an einer Adresse - ausgewertet
        // wird 1 Bit/Schalter (compressSwitches()).
        case MWset4:{
            uint8_t a=crsf.get_cmd_buffer(7);
            uint16_t s=((uint16_t)crsf.get_cmd_buffer(8)<<8)|crsf.get_cmd_buffer(9);
            uint8_t bits=compressSwitches(s);
            if(a==(uint8_t)config.modul_adress) einkanal_Data=bits;
            updateGroupFromAddress(a,bits);
            break;
        }
        case MWset4m:{
            uint8_t c=min((uint8_t)crsf.get_cmd_buffer(7),(uint8_t)7);
            for(uint8_t i=0;i<c;i++){
                uint8_t a=crsf.get_cmd_buffer(8+(3*i));
                uint16_t s=((uint16_t)crsf.get_cmd_buffer(9+(3*i))<<8)|crsf.get_cmd_buffer(10+(3*i));
                uint8_t bits=compressSwitches(s);
                if(a==(uint8_t)config.modul_adress) einkanal_Data=bits;
                updateGroupFromAddress(a,bits);
            }
            break;
        }
        // MWset liefert bereits 1 Bit/Schalter direkt.
        case MWset:{
            uint8_t a=crsf.get_cmd_buffer(7);
            uint8_t b=crsf.get_cmd_buffer(8);
            if(a==(uint8_t)config.modul_adress) einkanal_Data=b;
            updateGroupFromAddress(a,b);
            break;
        }
        case MWprop:break;
    }
}
uint8_t compressSwitches(uint16_t s){uint8_t r=0;for(uint8_t i=0;i<8;i++)r|=((s>>(i*2))&0x1)<<i;return r;}
