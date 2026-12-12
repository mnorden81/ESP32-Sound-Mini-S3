// WebServerManager.cpp - Weboberflaeche, REST-API und OTA-Update fuer
// ESP32-RC-Sound. Das komplette UI (HTML/CSS/JS) liegt im Flash (PROGMEM,
// RCSOUND_HTML) - server.send_P() streamt es direkt ohne RAM-Kopie oder
// String-Allokation pro Request.
#include "WebServerManager.h"
#include "config.h"
#include "pins.h"          // v0.09: HAS_PORT_C
#include <Arduino.h>
#include "XT_I2S_Audio.h"
#include "src/RC_Common/sport_lipo.h"
#include "src/RC_Common/gps_speed.h"
#include "src/RC_Common/CRSF_ESP32/crsf_esp32.h"
#include "src/RC_Common/uart_roles.h"
#include "src/RC_Common/web_common.h"   // OTA-Update, /rc_common.js (RC_Common)
#include "src/RC_Common/config_backup.h"   // v0.04: Einstellungs-Backups im Flash
#include "sound_store.h"     // Sound-Speicher (Flash)
#include "wav_check.h"       // v0.17: WAV-Kopf beim Hochladen pruefen
#include "mem_info.h"        // v0.06: Speicherbelegung Flash/RAM
#include "sound_map.h"       // v0.12: Sound-Zuordnung
#include "src/RC_Common/funk_link.h"   // v0.14: Funk (ESP-NOW)
#include "src/RC_Common/factory_reset.h"   // v0.19: Werkseinstellung
extern FunkLink funk;
extern uint8_t FunkMode_boot;

// Zugriff auf die CRSF-Instanz aus dem Hauptsketch (fuer Diagnose-Zaehler)
extern CRSF crsf;
extern bool gpsPinConflict; // beim Mini immer false (kein SBUS), bleibt fuer das Web-JSON
// Die tatsaechlich AKTIVEN (seit dem letzten Neustart geladenen) Port B/C-
// Werte - koennen von config.PortB_Role/PortC_Role abweichen, wenn
// seitdem ueber Web/Lua etwas geaendert, aber noch nicht neu gestartet
// wurde (siehe Erklaerung in ESP32_Sound_Mini_S3.ino).
extern uint8_t PortB_Role_boot;
extern uint8_t PortC_Role_boot;
extern bool PortC_Duplicate_boot;

// ── Weboberflaeche ───────────────────────────────────────────────────────
// v0.21: Die Seite steht lesbar in webpage.h und wird gzip-komprimiert aus
// dem Flash gesendet (webpage_gz.h, erzeugt von tools/webpage_gz.py).
// server.send_P() streamt sie ohne RAM-Kopie, der Browser entpackt sie.
#include "webpage_gz.h"


WebServer     WebServerManager::server(80);
int           WebServerManager::Menu             = 0;
String        WebServerManager::valueString      = "";
unsigned long WebServerManager::lastSdActivityMs = 0;

// v7.16: Cooldown-Dauer nach einer SD-Schreiboperation, bevor der naechste
// blockierende NVS-Flash-Schreibvorgang (saveConfigForce(), siehe loop() in
// ESP32_Sound_Mini_S3.ino) zugelassen wird. Feldbefund: ohne Stuetzkondensator am
// Modul (Versorgung ueber lange, duenne Leitung vom Empfaenger-BEC)
// reichte ein SD-Upload direkt gefolgt von einem sofortigen Config-Save aus,
// um einen Brownout-Reset-Loop auszuloesen; ein paar Sekunden Abstand (in
// der Praxis durch Umschalten zwischen Sound-Slots erzeugt) behoben es
// zuverlaessig. 3000ms bildet das nach.
static constexpr unsigned long SD_SAVE_COOLDOWN_MS = 3000;

void WebServerManager::markSdActivity() { lastSdActivityMs = millis(); }

bool WebServerManager::sdActivityCooldownActive() {
  return lastSdActivityMs != 0 && (millis() - lastSdActivityMs) < SD_SAVE_COOLDOWN_MS;
}

extern bool          Sound_on_web[RCSOUND_NUM_SLOTS];
extern uint16_t      channel_output[16];
extern XT_Wav_Class  Sound_loop;
extern XT_Wav_Class  Sound_shut;
extern XT_Wav_Class  Sound_start;
// Pointer-Array Sounds[] (Index 0=Motor/ungenutzt, 1..4=Sound1..Sound4,
// siehe ESP32_Sound_Mini_S3.ino) - deckt alle RCSOUND_NUM_SLOTS-1 Sounds ab.
extern XT_Wav_Class* Sounds[RCSOUND_NUM_SLOTS];
extern char          versionString[6];
extern bool          isValidEinSource(int c); // siehe ESP32_Sound_Mini_S3.ino
extern bool          BUS_OK; // fuer den WLAN-Live-Status in handleApiDebug(), siehe unten

// storedApSsid/-Password merken sich die Zugangsdaten aus begin() fuer
// einen spaeteren enableAP()-Aufruf (WLAN kann jederzeit zur Laufzeit
// gestartet werden, nicht nur beim Booten), apActive haelt den aktuellen
// (Laufzeit-)Zustand fest.
static char storedApSsid[32]     = "";
static char storedApPassword[64] = "";
static bool apActive             = false;

// URL-Dekodierung
String WebServerManager::urlDecode(const String& s) {
  String result = "";
  result.reserve(s.length());
  for (int i = 0; i < (int)s.length(); i++) {
    if (s[i] == '+') { result += ' '; }
    else if (s[i] == '%' && i+2 < (int)s.length()) {
      char hex[3] = { s[i+1], s[i+2], 0 };
      result += (char)strtol(hex, nullptr, 16);
      i += 2;
    } else { result += s[i]; }
  }
  return result;
}

// ── Routen registrieren - IMMER aus setup() aufgerufen, unabhaengig vom ──
// WifiPin-Zustand: das eigentliche Ein-/Ausschalten von AP-Funk und
// Webserver-Socket macht enableAP()/disableAP() weiter unten, getrennt
// davon. Registrierung der Routen selbst ist billig (nur Lambda-Zeiger in
// einer internen Liste), unabhaengig vom WLAN-Zustand jederzeit unkritisch.
void WebServerManager::begin(const char* apSsid, const char* apPassword) {
  strncpy(storedApSsid,     apSsid,     sizeof(storedApSsid)-1);     storedApSsid[sizeof(storedApSsid)-1]=0;
  strncpy(storedApPassword, apPassword, sizeof(storedApPassword)-1); storedApPassword[sizeof(storedApPassword)-1]=0;

  // Alle Requests auf einen Handler
  server.onNotFound([]() { WebServerManager::handleRequest(); });
  server.on("/", []()    { WebServerManager::handleRequest(); });
  server.on("/sport",         []() { WebServerManager::handleSport();     });
  server.on("/api/config", HTTP_GET,  []() { WebServerManager::handleApiConfig(); });
  server.on("/api/config", HTTP_POST, []() { WebServerManager::handleApiConfigPost(); });
  server.on("/api/debug",     []() { WebServerManager::handleApiDebug();  });
  server.on("/api/sound",     []() { WebServerManager::handleApiSound();  });
  // Sound-WAV per WLAN hochladen - zweiter Handler-Parameter ist der
  // eigentliche Upload-Callback (mehrfach pro Request, siehe HTTPUpload-
  // Status in handleApiSoundUploadData()); der erste wird einmal am Ende
  // aufgerufen und schickt die JSON-Antwort.
  server.on("/api/soundupload", HTTP_POST,
            []() { WebServerManager::handleApiSoundUpload(); },
            []() { WebServerManager::handleApiSoundUploadData(); });
  // Datei-Verwaltung - Status aller Sound-Dateien, gezieltes Loeschen einer
  // Sound-Datei.
  server.on("/api/soundfiles",  HTTP_GET,  []() { WebServerManager::handleApiSoundFiles(); });
  server.on("/api/sounddelete", HTTP_POST, []() { WebServerManager::handleApiSoundDelete(); });
  // v0.12: Sound-Zuordnung (Web-Tab "Speicher")
  server.on("/api/soundlib",    HTTP_GET,  []() { WebServerManager::handleApiSoundLib(); });
  server.on("/api/soundmap",    HTTP_POST, []() { WebServerManager::handleApiSoundMap(); });
  // Firmware-Update per WLAN (POST /api/otaupdate), /rc_common.js und
  // /api/uartroles kommen aus RC_Common (web_common.cpp), gleich in allen
  // Modulen. Schreibt in das inaktive OTA-Segment.
  webCommonRegister(server);
  funk.registerWeb(server);   // v0.14: GET /api/funk, POST /api/funk/reset
  // v0.04: Einstellungs-Backups im Flash (/api/backup/*, RC_Common), ersetzt
  // die SD-Backups (das Mini hat keine SD-Karte)
  cfgBackupRegister(server);
  rcFactoryRegister(server);   // v0.19: /api/factory, Werkseinstellung + Rueckholen
  // Manueller WLAN-Schalter (Web-Tab "WiFi"/Lua-Feld 174).
  server.on("/api/wifi_enable", HTTP_POST, []() { WebServerManager::handleApiWifiEnable(); });
  // Ein fehlgeschlagener AP-Start (z.B. WiFi-Treiber/Heap zum Zeitpunkt des
  // Aufrufs noch nicht bereit) ist im Serial-Log sichtbar (siehe enableAP()
  // weiter unten, wo softAP() tatsaechlich aufgerufen wird) - server.on()-
  // Routen muessen trotzdem hier, in begin(), einmalig registriert bleiben.
}

// ── AP tatsaechlich aktivieren (WiFi-Funk + Webserver-Socket) ────────────
// Aufrufbar sowohl beim Booten als auch zur Laufzeit: manuell (Web-Button/
// Lua-Feld 174) oder automatisch bei RC-Signalverlust (siehe
// wifiFailsafeCheck() in ESP32_Sound_Mini_S3.ino). Idempotent - ein bereits
// aktiver AP wird nicht doppelt gestartet. Der Freie-Heap-Log gilt fuer
// JEDEN AP-Start, nicht nur den beim Booten: WiFi.softAP() ist in diesem
// Projekt historisch die stoeranfaelligste Stelle ueberhaupt - ein AP-Start
// spaet im Betrieb (nach den Sound-Puffern, evtl. zusaetzlich fragmentiert
// durch Sound-Uploads) laeuft auf einem deutlich unguenstigeren Heap als
// der sorgfaeltig VOR AllocateSoundBuffers() platzierte Boot-Start - dieser
// Log macht das im Fehlerfall sichtbar.
void WebServerManager::enableAP() {
  if (apActive) return;
  Serial.printf("Freier Heap vor WLAN-Start: %u Bytes\n", (unsigned)ESP.getFreeHeap());
  // v0.14: mit Funk auf dessen Kanal (ein Funkteil fuer beides)
  bool apOk = WiFi.softAP(storedApSsid, storedApPassword, funk.active() ? funk.channel() : 1);
  funk.wifiChanged();
  if (!apOk) Serial.println("!!! FEHLER: WiFi.softAP() fehlgeschlagen !!!");
  IPAddress apIP, gw, subnet(255,255,255,0);
  if (!apIP.fromString(config.WiFi_IP)) apIP.fromString("192.168.1.1");
  gw = apIP;
  WiFi.softAPConfig(apIP, gw, subnet);
  server.begin();
  apActive = true;
  Serial.print("AP gestartet, IP: ");
  Serial.println(WiFi.softAPIP());
}

// ── AP wieder abschalten ──────────────────────────────────────────────────
// Schliesst den Webserver-Socket und schaltet den WLAN-Funk komplett ab
// (softAPdisconnect(true), nicht nur die Verbindungen trennen). Idempotent.
void WebServerManager::disableAP() {
  if (!apActive) return;
  server.stop();
  WiFi.softAPdisconnect(true);   // mit Funk bleibt die STA-Seite (ESP-NOW) an
  funk.wifiChanged();
  apActive = false;
  Serial.println("AP gestoppt.");
}

bool WebServerManager::isApActive() { return apActive; }
// handleApiWifiEnable() (POST /api/wifi_enable) steht weiter unten, in der
// Naehe der SD-Handler - braucht die dort bereits verfuegbaren
// Helfer sendJson()/sendOk() (in dieser Datei erst spaeter definiert).

// ── handleClient(): non-blocking, kehrt sofort zurueck ──────────────────
void WebServerManager::Webpage() {
  server.handleClient();
}

// ── /sport JSON-Endpunkt (LiPo Live-Daten) ──────────────────────────────
void WebServerManager::handleSport() {
  char json[512]; int pos = 0;
  pos += snprintf(json+pos, sizeof(json)-pos, "{");
  for (uint8_t i = 0; i < 2; i++) {
    pos += snprintf(json+pos, sizeof(json)-pos,
      "\"s%u\":{\"online\":%s,\"cells\":%u,\"total\":%.2f,\"min\":%.3f,\"soc\":%u,\"cv\":[",
      i, lipoSensor[i].online ? "true" : "false",
      lipoSensor[i].cellCount, lipoSensor[i].totalVoltage,
      lipoSensor[i].minCell, sportCalcSoC(lipoSensor[i].minCell));
    for (uint8_t c = 0; c < 6; c++)
      pos += snprintf(json+pos, sizeof(json)-pos, "%.3f%s",
        lipoSensor[i].cellVoltage[c], c < 5 ? "," : "");
    pos += snprintf(json+pos, sizeof(json)-pos, "]}%s", i < 1 ? "," : "");
  }
  pos += snprintf(json+pos, sizeof(json)-pos,
    ",\"pid0\":\"%02X\",\"pid1\":\"%02X\"}",
    config.sport_poll_id[0], config.sport_poll_id[1]);
  server.send(200, "application/json", json);
}


// ── JSON-Hilfsfunktionen ──────────────────────────────────────────────────
static void sendJson(WebServer& sv, const String& json) {
  sv.sendHeader("Cache-Control", "no-cache");
  sv.send(200, "application/json", json);
}
static void sendOk(WebServer& sv)  { sendJson(sv, "{\"ok\":true}"); }
static void sendErr(WebServer& sv) { sv.send(400, "application/json", "{\"error\":\"bad request\"}"); }

// jsonGetInt/jsonGetStr sind keine echte JSON-Bibliothek (das waere ein
// groesserer Umbau mit Hardware-Testbedarf), aber der Schluessel muss an
// einer Wortgrenze stehen (davor kein Namens-/Zahlenzeichen), sonst wuerde
// z.B. der Schluessel "mode" faelschlich mitten in "motor_mode" matchen.
// Optionaler Leerraum zwischen ":" und dem Wert wird toleriert.
static bool jsonFindKey(const String& body, const char* key, int& valueStart) {
  String k = "\"" + String(key) + "\"";
  int searchFrom = 0;
  for (;;) {
    int pos = body.indexOf(k, searchFrom);
    if (pos < 0) return false;
    // Zeichen VOR dem Schluessel darf kein Namensbestandteil eines laengeren
    // Schluessels sein (z.B. verhindert das "mode" in "motor_mode" zu matchen,
    // wenn direkt davor ein Buchstabe/Ziffer/_ steht statt eines Trennzeichens).
    bool boundaryOk = (pos == 0) || !(isalnum((unsigned char)body[pos-1]) || body[pos-1]=='_');
    int afterKey = pos + k.length();
    int colon = afterKey;
    while (colon < (int)body.length() && isspace((unsigned char)body[colon])) colon++;
    if (boundaryOk && colon < (int)body.length() && body[colon] == ':') {
      valueStart = colon + 1;
      while (valueStart < (int)body.length() && isspace((unsigned char)body[valueStart])) valueStart++;
      return true;
    }
    searchFrom = pos + 1; // Kandidat verworfen, weitersuchen (z.B. war es Teil eines laengeren Keys)
  }
}
static bool jsonGetInt(const String& body, const char* key, int& out) {
  int vs;
  if (!jsonFindKey(body, key, vs)) return false;
  out = body.substring(vs).toInt();
  return true;
}
static bool jsonGetStr(const String& body, const char* key, char* out, size_t maxlen) {
  int vs;
  if (!jsonFindKey(body, key, vs)) return false;
  if (vs >= (int)body.length() || body[vs] != '"') return false;
  vs++; // öffnendes Anführungszeichen überspringen
  int end = body.indexOf('"', vs);
  if (end < 0) return false;
  String val = body.substring(vs, end);
  strncpy(out, val.c_str(), maxlen - 1);
  out[maxlen - 1] = '\0';
  return true;
}

// JSON-Sonderzeichen in Ausgabewerten escapen (SSID, Passwort, Geraetename
// werden sonst direkt konkateniert - ein Anfuehrungszeichen oder Backslash
// darin erzeugt sonst ungueltiges JSON, das der Browser-Parser ablehnt).
static String jsonEscape(const char* s) {
  String out;
  for (const char* p = s; *p; ++p) {
    switch (*p) {
      case '"':  out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n";  break;
      case '\r': out += "\\r";  break;
      case '\t': out += "\\t";  break;
      default:
        if ((uint8_t)*p < 0x20) { /* sonstige Steuerzeichen ueberspringen */ }
        else out += *p;
    }
  }
  return out;
}


// ── POST /api/config ─────────────────────────────────────────────────────
// Schreibt Settings, WiFi und S.Port Poll-IDs.
// Body: JSON mit beliebigen der folgenden Felder (alle optional):
//   settings: { modul_adr, mkan_adr0, mkan_adr1,
//               portb_role, portb_baud, portc_role, portc_baud }
//               (portb_mode/portc_mode aus Sicherungen bis
//               v0.02 werden umgerechnet, portc_gps aus v0.01: 1 -> GPS)
//   wifi:     { ssid, pass, ip, device }
//   sport:    { poll_id0, poll_id1 }  (Hex-String, z.B. "A1")
void WebServerManager::handleApiConfigPost() {
  if (!server.hasArg("plain")) { sendErr(server); return; }
  const String& body = server.arg("plain");
  bool changed = false;
  int  v;

  // Settings
  if (jsonGetInt(body, "modul_adr",  v)) { config.modul_adress               = constrain(v,0,20);   changed=true; }
  // Die unabhaengigen MKan-Gruppenadressen - jede fuer sich auf 0-255
  // begrenzt (255=Gruppe deaktiviert), wie auch im CRSF-Parametermenue
  // (siehe crsfWriteParam() in ESP32_Sound_Mini_S3.ino). Duerfen sich
  // unterscheiden oder gleich sein - hier keine Reihenfolge/Eindeutigkeit
  // erzwungen (siehe Kommentar in config.h/EK_Gruppen_Adresse).
  if (jsonGetInt(body, "mkan_adr0", v)) { config.EK_Gruppen_Adresse[0]       = constrain(v,0,255);  changed=true; }
  if (jsonGetInt(body, "mkan_adr1", v)) { config.EK_Gruppen_Adresse[1]       = constrain(v,0,255);  changed=true; }
  // Port B / Port C - wirkt erst nach einem Neustart
  // (siehe setup() in ESP32_Sound_Mini_S3.ino, PortB_Role_boot/
  // PortC_Role_boot). Anders als im CRSF/Lua-Menue (1-Byte-
  // Wertebereich, siehe dort) ist die Baudrate hier ueber JSON wirklich
  // frei eingebbar, kein Snapping auf eine feste Liste.
  if (jsonGetInt(body, "portb_role", v)) { config.PortB_Role = uartRoleClamp(v); changed=true;
    Serial.printf("[API] Port B Rolle -> %s (wirkt erst nach Neustart)\n", uartRoleName(config.PortB_Role)); }
  else if (jsonGetInt(body, "portb_mode", v)) { config.PortB_Role = uartRoleFromSoundMiniLegacy(v); changed=true; }
  // v0.03: UART_BAUD_AUTO = "Auto" (GPS sucht die Baudrate selbst)
  if (jsonGetInt(body, "portb_baud", v)) { config.PortB_Baud = (uint32_t)v == UART_BAUD_AUTO ? UART_BAUD_AUTO : (uint32_t)constrain(v,300,2000000); changed=true; }
  if (jsonGetInt(body, "portc_role", v)) { config.PortC_Role = uartRoleClamp(v); changed=true;
    Serial.printf("[API] Port C Rolle -> %s (wirkt erst nach Neustart)\n", uartRoleName(config.PortC_Role)); }
  else if (jsonGetInt(body, "portc_mode", v)) { config.PortC_Role = uartRoleFromSoundMiniLegacy(v); changed=true; }
  else if (jsonGetInt(body, "portc_gps", v)) { config.PortC_Role = v ? UROLE_GPS : UROLE_OFF;
    config.PortC_Baud = uartRoleDefaultBaud(UROLE_GPS); changed=true; }
  if (jsonGetInt(body, "portc_baud", v)) { config.PortC_Baud = (uint32_t)v == UART_BAUD_AUTO ? UART_BAUD_AUTO : (uint32_t)constrain(v,300,2000000); changed=true; }

  // WiFi
  { char tmp[64];
    if (jsonGetStr(body, "ssid",   config.WiFi_SSID,     sizeof(config.WiFi_SSID)))     changed=true;
    if (jsonGetStr(body, "pass",   config.WiFi_Password, sizeof(config.WiFi_Password))) changed=true;
    if (jsonGetStr(body, "ip",     config.WiFi_IP,       sizeof(config.WiFi_IP)))       changed=true;
    if (jsonGetStr(body, "device", config.Device_Name,   sizeof(config.Device_Name)))   changed=true;
    (void)tmp;
  }
  // WLAN-Failsafe-Einstellungen (der manuelle "WLAN jetzt"-Schalter laeuft
  // NICHT hierueber, sondern ueber /api/wifi_enable).
  if (jsonGetInt(body, "wifi_auto_enable",  v)) { config.WifiAutoEnable     = constrain(v,0,1) ? true : false; changed=true; }
  if (jsonGetInt(body, "wifi_auto_timeout", v)) { config.WifiAutoTimeoutSec = (uint16_t)constrain(v,5,240);    changed=true; }
  // "WLAN dauerhaft an" (siehe config.h) - rein persistierte Einstellung wie
  // 175/176 (Auto-Failsafe) oder portb_role/portc_role oben: wirkt erst ab
  // dem naechsten Bootvorgang, KEIN sofortiges enableAP() hier. Bewusst so
  // (seit v7.15) - ein WLAN-Start zur Laufzeit ist historisch die
  // fehleranfaelligste Operation in diesem Projekt (Heap-Fragmentierung,
  // siehe SDCardInit()-Kommentar in ESP32_Sound_Mini_S3.ino); ein Aufruf aus
  // diesem HTTP-Handler heraus ist dafuer unnoetiges zusaetzliches Risiko,
  // da der AP durch den Default "an" beim Booten ohnehin schon laeuft.
  if (jsonGetInt(body, "wifi_always_on", v)) {
      config.WifiAlwaysOn = constrain(v,0,1) ? true : false;
      changed = true;
  }

  // v0.14: Funk, wirkt nach Neustart
  if (jsonGetInt(body, "funk_mode", v)) { config.FunkMode = (uint8_t)constrain(v,0,2); changed=true; }
  if (jsonGetInt(body, "funk_id",   v)) { config.Funk.id     = (uint8_t)constrain(v,1,255); changed=true; }
  if (jsonGetInt(body, "funk_ch",   v)) { config.Funk.ch     = (uint8_t)constrain(v,1,13);  changed=true; }
  if (jsonGetInt(body, "funk_pwr",  v)) { config.Funk.pwr    = (uint8_t)constrain(v,2,20);  changed=true; }
  if (jsonGetInt(body, "funk_rate", v)) { config.Funk.rateMs = (uint8_t)constrain(v,0,50);  changed=true; }
  if (jsonGetInt(body, "funk_back", v)) { config.Funk.back   = (v != 0);                    changed=true; }
  funkConfigClamp(config.Funk);

  // S.Port Poll-IDs (Hex-String "A1" → uint8_t 0xA1)
  { char tmp[8];
    if (jsonGetStr(body, "poll_id0", tmp, sizeof(tmp)))
      { config.sport_poll_id[0]=(uint8_t)strtol(tmp,nullptr,16); changed=true; }
    if (jsonGetStr(body, "poll_id1", tmp, sizeof(tmp)))
      { config.sport_poll_id[1]=(uint8_t)strtol(tmp,nullptr,16); changed=true; }
  }
  // v0.18: Zellen-Quelle (Index 0..7, RC_Common sportSourceOptions())
  if (jsonGetInt(body, "sport_src", v)) { config.sport_src = sportSourceClamp(v); changed=true; }
  // v0.21: Leckagesensor (wirkt sofort), leak_test = 10 s Test-Alarm
  if (leakConfigApply(body, config.Leak)) changed = true;

  // v7.16: nur noch markDirty() statt eines sofortigen, blockierenden
  // saveConfigForce() hier im HTTP-Handler - der eigentliche NVS-Schreib-
  // vorgang passiert jetzt ausschliesslich ueber die debounced Pruefung in
  // loop() (ESP32_Sound_Mini_S3.ino), die zusaetzlich einen SD-Aktivitaets-
  // Cooldown beachtet (siehe sdActivityCooldownActive()). Aendert nichts an
  // der Persistenz (spaetestens ~500ms-3.5s spaeter gespeichert), reduziert
  // aber das Risiko eines Brownouts, wenn kurz zuvor auf die SD-Karte
  // geschrieben wurde.
  if (changed) { markDirty(); }
  sendOk(server);
}

// ── GET /api/config ───────────────────────────────────────────────────────
// Alle Konfigurationswerte als JSON.
// Felder: motor{}, sounds[], settings{}, sport{}, wifi{}, version
// Eigene Funktion (nicht Teil von handleApiConfig()), damit derselbe JSON-
// String an mehreren Stellen genutzt werden kann.
String WebServerManager::buildConfigJson() {
  String j = "{";

  // Motor (Sound 0)
  j += "\"motor\":{";
  j += "\"source\":"     + String(config.Source_Start_Sound[0]) + ",";
  j += "\"speed_src\":"  + String(config.Source_Speed_Sound_0)  + ",";
  j += "\"vol\":"        + String(config.Volumen_Sound[0])       + ",";
  j += "\"mode\":"       + String(config.throttle_mode)          + ",";
  j += "\"toggle\":"     + String(config.engine_on_toggle)       + ",";
  j += "\"rpm_min\":"    + String(config.Min_Speed_Sound_0)      + ",";
  j += "\"rpm_max\":"    + String(config.Max_Speed_Sound_0)      + ",";
  j += "\"shutdown_s\":" + String(config.shutdowndelay)          + ",";
  j += "\"ramp\":"       + String(config.throttle_ramp)          + ",";
  j += "\"deadband\":"   + String(config.throttle_dead_band)     + "},";

  // Sounds 1-4, deckt RCSOUND_NUM_SLOTS-1 vollstaendig ab
  j += "\"sounds\":[";
  for (int i = 1; i < RCSOUND_NUM_SLOTS; i++) {
    if (i > 1) j += ",";
    j += "{\"id\":"     + String(i)                            + ",";
    j += "\"source\":"  + String(config.Source_Start_Sound[i]) + ",";
    j += "\"vol\":"     + String(config.Volumen_Sound[i])       + ",";
    j += "\"mode\":"    + String(config.Mode_Sound[i])          + "}";
  }
  j += "],";

  // Einstellungen
  j += "\"settings\":{";
  j += "\"portb_role\":" + String(config.PortB_Role) + ",";
  j += "\"portb_baud\":" + String(config.PortB_Baud) + ",";
  // Rollenliste + Standard-Baudraten aus RC_Common (uart_roles.h), Index in
  // beiden Listen == Rollennummer, gilt fuer Port B und C.
  j += "\"portb_options\":\"" + String(uartRoleOptions()) + "\",";
  j += "\"portb_baud_defaults\":[";
  for (uint8_t i = 0; i < UROLE_COUNT; i++) {
    if (i > 0) j += ",";
    j += String(uartRoleDefaultBaud(i));
  }
  j += "],";
  j += "\"portc_role\":" + String(config.PortC_Role) + ",";
  j += "\"portc_baud\":" + String(config.PortC_Baud) + ",";
  j += "\"portc_dup\":"  + String(PortC_Duplicate_boot ? 1 : 0) + ",";
  j += "\"portc_present\":" + String(HAS_PORT_C ? 1 : 0) + ",";   // v0.09: C3 ohne Port C
  j += leakConfigJson(config.Leak) + ",";   // v0.21: Leckagesensor (RC_Common)
  // Sound-Speicher (Flash): Zustand und Platz.
  j += "\"storage_active\":\""  + String(soundStoreName()) + "\",";
  j += "\"storage_ready\":"   + String(soundStoreReady() ? 1 : 0) + ",";
  j += "\"storage_total\":"   + String((double)soundStoreTotalBytes(), 0) + ",";
  j += "\"storage_used\":"    + String((double)soundStoreUsedBytes(), 0) + ",";
  j += "\"modul_adr\":"  + String(config.modul_adress)            + ",";
  // Die MKan-Gruppenadressen (auch ueber das CRSF-Parametermenue am Sender
  // einstellbar).
  j += "\"mkan_adr0\":"  + String(config.EK_Gruppen_Adresse[0])   + ",";
  j += "\"mkan_adr1\":"  + String(config.EK_Gruppen_Adresse[1])   + "},";

  // S.Port Poll-IDs
  char p0[4], p1[4];
  snprintf(p0, sizeof(p0), "%02X", config.sport_poll_id[0]);
  snprintf(p1, sizeof(p1), "%02X", config.sport_poll_id[1]);
  j += "\"sport\":{\"poll_id0\":\"" + String(p0) + "\",\"poll_id1\":\"" + String(p1) + "\",\"sport_src\":" + String(config.sport_src) + "},";

  // WiFi
  j += "\"wifi\":{";
  j += "\"pass\":\""   + jsonEscape(config.WiFi_Password) + "\",";
  j += "\"ssid\":\""   + jsonEscape(config.WiFi_SSID)     + "\",";
  j += "\"ip\":\""     + jsonEscape(config.WiFi_IP)     + "\",";
  j += "\"device\":\"" + jsonEscape(config.Device_Name) + "\",";
  // WLAN-Failsafe-Einstellungen (persistiert) - der aktuelle Live-Zustand
  // (gerade an/aus, RC-Signal da/weg) steht bewusst NICHT hier, sondern in
  // /api/debug (haeufiger abgefragt, siehe handleApiDebug()).
  j += "\"auto_enable\":"  + String(config.WifiAutoEnable ? 1 : 0)   + ",";
  j += "\"auto_timeout\":" + String(config.WifiAutoTimeoutSec)      + ",";
  j += "\"always_on\":"    + String(config.WifiAlwaysOn ? 1 : 0)    + "},";

  // v0.12: Sound-Zuordnung (Datei je Platz), wird beim Import ueber
  // /api/soundmap wieder eingespielt
  j += "\"sound_files\":{";
  for (int i = 0; i < SND_FILE_SLOTS; i++) {
    if (i) j += ",";
    j += "\"" + soundMapSlotKey(i) + "\":\"" + jsonEscape(config.Sound_File[i]) + "\"";
  }
  j += "},";

  // v0.14: Funk (mode = gespeichert, boot = beim Start aktiv)
  j += "\"funk\":{\"mode\":" + String(config.FunkMode) + ",\"boot\":" + String(FunkMode_boot);
  j += ",\"id\":" + String(config.Funk.id) + ",\"ch\":" + String(config.Funk.ch);
  j += ",\"pwr\":" + String(config.Funk.pwr) + ",\"rate\":" + String(config.Funk.rateMs);
  j += ",\"back\":" + String(config.Funk.back ? 1 : 0) + "},";
  j += "\"version\":\"" + String(versionString) + "\"";
  j += "}";
  return j;
}

void WebServerManager::handleApiConfig() {
  sendJson(server, buildConfigJson());
}

// ── POST /api/soundupload?name=...[&slot=...] ─────────────────────────────
// Sound-WAV-Dateien direkt per WLAN in den Sound-Speicher hochladen.
// v0.12: die Datei behaelt ihren Namen (die Weboberflaeche ersetzt vorher
// Umlaute und Leerzeichen); erlaubt sind nur A-Z a-z 0-9 _ - und ".wav"
// (soundNameOk(strict), kein beliebiges Schreiben ins Dateisystem). Mit
// slot=loop|shut|start|1..N wird die Datei danach gleich diesem Platz
// zugeordnet (Tabs Motor/Sounds). Alle Plaetze, die die Datei schon
// benutzen, werden vorher angehalten (soundMapCloseUsers()) und die
// Motor-Plaetze danach neu geladen.
static bool isValidSoundUploadName(const String& name) {
  return soundNameOk(name.c_str(), true);
}

// ── v7.11: Datei-Deskriptoren waehrend Upload/Loeschen voruebergehend freigeben
// Der ESP32 erlaubt nur max_files gleichzeitig offene Dateien auf der SD-Karte
// (vfs_fat, Standardwert 5 - siehe SDCardInit() im .ino, wo ausfuehrlich steht,
// warum dieser Wert NICHT erhoeht werden darf: max_files=15 hat in v7.07..v7.10
// reproduzierbar den WLAN-Start zerstoert).
// Von diesen 5 Deskriptoren sind 3 permanent durch die Motor-Dateien
// (loop/shut/start.wav) belegt - LoadFiles() oeffnet sie EINMAL beim Boot und
// schliesst sie nie wieder, auch wenn der Motor gar nicht laeuft. Zusammen mit
// jedem gerade aktiven Sound1-4 blieb fuer den Upload oft kein einziger
// Deskriptor mehr uebrig -> soundFS().open() scheiterte mit "no free file descriptors"
// und es traf je nach zufaellig gerade offenen Sounds mal Slot 1, mal 3, mal 8.
// Loesung ohne jeden zusaetzlichen Speicherbedarf: die NICHT gerade
// abspielenden Motor-Handles fuer die Dauer des Uploads schliessen und danach
// wieder laden. Ein aktuell abspielender Motor-Sound wird bewusst in Ruhe
// gelassen (Playing-Abfrage) - im Normalfall laeuft er ohnehin nicht, weil der
// AP per Failsafe nur ohne gueltiges RC-Signal hochkommt.
// WICHTIG: UnLoadWavFile()/LoadWavFile() nehmen den (nicht rekursiven)
// SD-Mutex selbst - beide Funktionen duerfen deshalb NUR AUSSERHALB eines
// eigenen sdMutexTake()/sdMutexGive()-Fensters aufgerufen werden (sonst
// Deadlock), genau wie beim Ziel-Sound in den Aufrufern weiter unten.
static XT_Wav_Class* const kMotorSounds[3] = { &Sound_loop, &Sound_shut, &Sound_start };

// Schliesst die ungenutzten Motor-Handles; "except" (der Sound, den der
// Aufrufer ohnehin selbst schliesst/laedt) wird uebersprungen.
// Rueckgabe: Bitmaske der tatsaechlich geschlossenen Handles fuer restore...().
// v7.12: deckt jetzt NICHT nur die 3 Motor-Dateien ab, sondern auch die 4
// Sound-Slots. Grund: handleSound() im .ino schliesst das Handle eines Slots
// erst, wenn dessen Quelle wieder AUS geht UND die Wiedergabe beendet ist -
// ein Slot, dessen Quelle dauerhaft anliegt (z.B. Quelle "immer an", oder ein
// Schalter, der angeschaltet stehen bleibt), belegt seinen Deskriptor also
// dauerhaft weiter, obwohl gar nichts mehr zu hoeren ist. Genau diese Slots
// haben den knappen Vorrat zusaetzlich zu den Motor-Dateien aufgebraucht.
// Bit 0-2 = Motor (loop/shut/start), Bit 3-6 = Sounds[1..4].
static uint32_t releaseIdleSoundHandles(XT_Wav_Class* except) {
  uint32_t mask = 0;
  for (uint8_t i = 0; i < 3; i++) {
    XT_Wav_Class* s = kMotorSounds[i];
    if (s == except)  continue;  // behandelt der Aufrufer selbst
    if (s->Playing)   continue;  // laeuft gerade - Handle in Ruhe lassen
    if (!s->WavFile)  continue;  // war gar nicht offen - siehe WICHTIG unten
    s->UnLoadWavFile();
    mask |= (1ul << i);
  }
  for (uint8_t n = 1; n <= RCSOUND_NUM_SOUNDS; n++) {
    XT_Wav_Class* s = Sounds[n];
    if (s == nullptr) continue;
    if (s == except)  continue;
    if (s->Playing)   continue;  // laufende Wiedergabe nicht unterbrechen
    if (!s->WavFile)  continue;  // war gar nicht offen - siehe WICHTIG unten
    s->UnLoadWavFile();
    mask |= (1ul << (n + 2));
  }
  return mask;
}

// Gegenstueck: laedt GENAU die Handles wieder, die oben geschlossen wurden.
// WICHTIG: Die Maske darf ausschliesslich Handles enthalten, die vorher
// tatsaechlich offen waren (deshalb die WavFile-Abfrage oben). Wuerde hier ein
// Slot geladen, der vorher zu war, haette der Upload am Ende MEHR offene
// Dateien hinterlassen als vorher - bei nur 5 verfuegbaren Deskriptoren waere
// das sofort der naechste "no free file descriptors"-Fehler, und zwar als
// Dauerzustand.
static void restoreSoundHandles(uint32_t mask) {
  for (uint8_t i = 0; i < 3; i++)
    if (mask & (1ul << i)) kMotorSounds[i]->LoadWavFile();
  for (uint8_t n = 1; n <= RCSOUND_NUM_SOUNDS; n++)
    if ((mask & (1ul << (n + 2))) && Sounds[n]) Sounds[n]->LoadWavFile();
}

// ── v7.12: Diagnose fuer fehlgeschlagene Sound-Uploads ───────────────────
// Bei einem gescheiterten Upload stand bisher nur ein Fehlercode in der
// Weboberflaeche ("sd_write"), im Serial-Log aber nichts Verwertbares. Diese
// Zeile macht die drei plausiblen Ursachen auf einen Blick unterscheidbar:
//   - Karte voll          -> frei(Bytes) sehr klein bzw. < Dateigroesse
//   - Deskriptor-Engpass  -> motor=<Maske> zeigt, wieviele Handles frei waren
//   - Speicher/sonstiges  -> heap
static void logSdUploadFail(const char* name, const char* err,
                            uint32_t motorMask, uint32_t bytesSoFar) {
  uint64_t total = 0, used = 0;
  // Liefert 0, wenn der Sound-Speicher nicht verfuegbar ist - auch das ist
  // eine verwertbare Aussage.
  total = soundStoreTotalBytes();
  used  = soundStoreUsedBytes();
  Serial.printf("[Upload] FEHLER %s bei /%s | geschrieben=%u B | "
                "Speicher: %llu frei von %llu B (Bibliothek belegt %llu B) | freigegebene Handles=0x%08X | Heap=%u\n",
                err, name, (unsigned)bytesSoFar,
                (unsigned long long)(total > used ? total - used : 0),
                (unsigned long long)total,
                (unsigned long long)soundStoreLibUsedBytes(), motorMask,
                (unsigned)ESP.getFreeHeap());
}

// Zustand waehrend eines laufenden Uploads (ein Upload zur Zeit - der ESP32-
// WebServer bearbeitet Requests ohnehin nacheinander, nicht parallel).
static File   uploadFile;
static bool   uploadMutexHeld = false;
static bool   uploadFailed    = false;
static String uploadErrCode;
static uint32_t uploadBytes   = 0;
// v7.11: Bitmaske der fuer die Dauer des Uploads freigegebenen Motor-Handles
// (siehe releaseIdleSoundHandles()) - am Ende wieder herzustellen.
static uint32_t uploadMotorMask = 0;
// v0.17: WAV-Kopf pruefen, BEVOR die alte Datei geloescht wird. Die ersten
// WAV_CHECK_HDR Bytes werden gepuffert; erst wenn sie geprueft sind, wird
// die alte Datei entfernt und die neue geoeffnet (uploadCheckAndOpen()). Faellt
// die Pruefung durch, bleibt die alte Datei unveraendert.
static uint8_t uploadHdr[WAV_CHECK_HDR];
static size_t  uploadHdrLen    = 0;
static bool    uploadHdrDone   = false;
static bool    uploadTargetOpen = false;   // alte Datei entfernt, neue angelegt

// v0.17: WAV-Kopf in uploadHdr pruefen; wenn gut, alte Datei entfernen,
// neue anlegen und den gepufferten Anfang schreiben. total = Dateigroesse,
// wenn der Upload schon zu Ende ist (sonst 0). false = Fehler (uploadFailed
// gesetzt). Laeuft mit gehaltenem Mutex (seit UPLOAD_FILE_START).
static bool uploadCheckAndOpen(const String& name, uint32_t total) {
  uploadHdrDone = true;
  const char* err = wavCheckHeader(uploadHdr, uploadHdrLen, total);
  if (err) {
    uploadFailed = true; uploadErrCode = err;
    Serial.printf("[Upload] /%s abgelehnt: %s\n", name.c_str(), err);
    return false;
  }
  soundFS().remove("/" + name);
  if (soundFS().exists("/" + name)) {
    // Datei liess sich trotz Schliessversuch nicht entfernen - lieber
    // sauber mit Fehler abbrechen als stillschweigend an die alte Datei
    // anzuhaengen. Haeufigste Ursache auf SD: FAT-Attribut
    // "schreibgeschuetzt" (Abhilfe am PC: attrib -r X:\*.wav).
    uploadFailed = true; uploadErrCode = "sd_locked";
    logSdUploadFail(name.c_str(), "sd_locked (Datei schreibgeschuetzt?)", uploadMotorMask, 0);
    return false;
  }
  uploadTargetOpen = true;
  uploadFile = soundFS().open("/" + name, FILE_WRITE);
  if (!uploadFile) {
    uploadFailed = true; uploadErrCode = "sd_write";
    logSdUploadFail(name.c_str(), "sd_write (open fehlgeschlagen)", uploadMotorMask, 0);
    return false;
  }
  Serial.printf("[SD-Upload] Start: /%s\n", name.c_str());
  size_t w = uploadFile.write(uploadHdr, uploadHdrLen);
  uploadBytes += w;
  if (w != uploadHdrLen) {
    uploadFailed = true; uploadErrCode = "sd_write";
    logSdUploadFail(name.c_str(), "sd_write (Teilschreibvorgang)", uploadMotorMask, uploadBytes);
    return false;
  }
  return true;
}

// Eigentlicher Upload-Callback: wird vom ESP32-WebServer fuer JEDES Haeppchen
// der multipart/form-data-Uebertragung erneut aufgerufen (upload.status
// durchlaeuft START -> mehrfach WRITE -> END, oder ABORTED bei Abbruch). Die
// Datei wird dabei haeppchenweise direkt auf die SD-Karte geschrieben, NIE
// komplett im RAM gepuffert (WAV-Dateien koennen mehrere hundert KB gross
// sein - das wuerde den ~300 KB Heap des ESP32 sonst leicht sprengen).
// Der SD-Mutex wird schon bei START genommen und erst bei END/ABORTED wieder
// freigegeben - also fuer die GESAMTE Upload-Dauer, nicht nur pro Haeppchen -
// sonst koennte die Sound-Wiedergabe mitten in eine gerade unvollstaendige
// Datei hineinlesen.
void WebServerManager::handleApiSoundUploadData() {
  HTTPUpload& upload = server.upload();

  if (upload.status == UPLOAD_FILE_START) {
    uploadFailed = false; uploadErrCode = ""; uploadBytes = 0; uploadMutexHeld = false;
    uploadMotorMask = 0;

    String name = server.arg("name");
    if (!isValidSoundUploadName(name)) {
      uploadFailed = true; uploadErrCode = "bad_name";
      return;
    }

    // v7.09 Bugfix: ist die Datei GERADE aktiv (z.B. Sound im Loop-Modus
    // waehrend er laeuft, oder eine der drei Motor-Dateien - deren Handle ist
    // seit LoadFiles() beim Boot ohnehin dauerhaft offen), haelt die Audio-
    // Engine ihr WavFile-Handle noch offen. FILE_WRITE haengt bei der
    // Arduino-SD-Bibliothek an eine bereits vorhandene Datei AN statt sie zu
    // ueberschreiben (O_APPEND); das anschliessende soundFS().remove() sollte das
    // verhindern, schlaegt aber auf eine noch geoeffnete Datei haeufig fehl -
    // und der Rueckgabewert wurde bisher NICHT geprueft. Ergebnis: der
    // Upload haengte sich stillschweigend HINTEN an die alte Datei an, statt
    // sie zu ersetzen (meldete trotzdem "ok", die Datei begann aber
    // weiterhin mit dem alten Sound) - Ursache fuer "Sound X laesst sich
    // nicht ueberschreiben", waehrend andere, gerade nicht aktive Slots
    // problemlos funktionierten.
    // Fix: das Sound-Objekt hier VORHER aktiv schliessen, UND den Erfolg von
    // soundFS().remove() pruefen statt ihn zu ignorieren.
    // WICHTIG: UnLoadWavFile()/LoadWavFile() nehmen den SD-Mutex JEWEILS
    // SELBST (siehe XT_I2S_Audio.cpp) - er ist NICHT rekursiv, ein Aufruf
    // waehrend wir ihn selbst schon halten wuerde also sofort blockieren
    // (Deadlock). Deshalb hier schliessen, BEVOR wir unten sdMutexTake()
    // fuer den eigentlichen Schreibvorgang nehmen.
    // v0.12: alle Plaetze, die diese Datei benutzen (Sound-Zuordnung),
    // anhalten und schliessen.
    soundMapCloseUsers(name.c_str());
    // v7.11: zusaetzlich die ungenutzten Motor-Handles freigeben, damit fuer
    // soundFS().open() unten garantiert ein Deskriptor frei ist (siehe
    // releaseIdleSoundHandles()). Muss - wie das Schliessen des Ziel-Sounds
    // direkt darueber - VOR sdMutexTake() passieren (Deadlock-Gefahr).
    uint32_t motorMask = releaseIdleSoundHandles(nullptr);

    if (!sdMutexTake(3000)) {
      uploadFailed = true; uploadErrCode = "sd_busy";
      logSdUploadFail(name.c_str(), "sd_busy", motorMask, 0);
      soundMapReloadUsers(name.c_str()); // vorherigen Zustand wiederherstellen
      restoreSoundHandles(motorMask);
      return;
    }
    uploadMutexHeld = true;
    uploadMotorMask   = motorMask;

    // v0.17: Alte Datei erst entfernen, wenn der WAV-Kopf geprueft ist
    // (uploadCheckAndOpen() beim ersten Schreiben).
    uploadHdrLen = 0; uploadHdrDone = false; uploadTargetOpen = false;

  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (uploadFailed) return; // vorheriger Fehler - Rest verwerfen
    const uint8_t* buf = upload.buf;
    size_t n = upload.currentSize;
    if (!uploadHdrDone) {
      // v0.17: Dateianfang sammeln, bis WAV_CHECK_HDR Bytes da sind
      size_t take = WAV_CHECK_HDR - uploadHdrLen;
      if (take > n) take = n;
      memcpy(uploadHdr + uploadHdrLen, buf, take);
      uploadHdrLen += take; buf += take; n -= take;
      if (uploadHdrLen < WAV_CHECK_HDR) return;   // noch zu wenig - naechstes Haeppchen
      if (!uploadCheckAndOpen(server.arg("name"), 0)) return;
    }
    if (!uploadFile || n == 0) return;
    size_t written = uploadFile.write(buf, n);
    uploadBytes += written;
    if (written != n) {
      uploadFailed = true; uploadErrCode = "sd_write"; // z.B. SD-Karte voll
      // Teilschreibvorgang - typischstes Zeichen fuer eine volle Karte.
      logSdUploadFail(server.arg("name").c_str(), "sd_write (Teilschreibvorgang)",
                      uploadMotorMask, uploadBytes);
    }

  } else if (upload.status == UPLOAD_FILE_END || upload.status == UPLOAD_FILE_ABORTED) {
    if (upload.status == UPLOAD_FILE_ABORTED) { uploadFailed = true; uploadErrCode = "aborted"; }
    // v0.17: kleine Datei (unter WAV_CHECK_HDR Bytes) - jetzt pruefen
    if (!uploadFailed && !uploadHdrDone) uploadCheckAndOpen(server.arg("name"), (uint32_t)uploadHdrLen);
    if (uploadFile) uploadFile.close();
    if (uploadFailed && uploadTargetOpen) {
      // Unvollstaendige/fehlerhafte Datei nicht im Speicher stehen lassen.
      // v0.17: nur wenn die neue Datei schon angelegt war - bei einem
      // abgelehnten WAV-Kopf bleibt die alte Datei unveraendert.
      String name = server.arg("name");
      if (isValidSoundUploadName(name)) soundFS().remove("/" + name);
    } else if (!uploadFailed) {
      Serial.printf("[SD-Upload] Fertig: %u Bytes\n", (unsigned)uploadBytes);
    }
    uint32_t      motorMask = uploadMotorMask;
    uploadMotorMask   = 0;
    if (uploadMutexHeld) { sdMutexGive(); uploadMutexHeld = false; }
    // Ab hier halten wir den SD-Mutex NICHT mehr - LoadWavFile() darf ihn
    // jetzt gefahrlos selbst nehmen (siehe Kommentar oben bei UPLOAD_FILE_START).
    // Erfolg: laedt den Sound mit dem NEUEN Inhalt neu - sonst bliebe er bis
    // zum naechsten Trigger (Sound1-4) bzw. bis zum naechsten Reboot
    // (Motor-Loop/Shut/Start, die sonst nie neu geladen werden) stumm.
    // Fehler/Abbruch: die Datei wurde oben geloescht, LoadWavFile() schlaegt
    // dann korrekt fehl und setzt FileOK=false (kein Sound mehr auf diesem
    // Slot, bis ein neuer Upload klappt).
    String upName = server.arg("name");
    if (isValidSoundUploadName(upName)) {
      // v0.12: Tabs Motor/Sounds laden mit slot=... hoch -> gleich zuordnen
      int slot = soundMapSlotFromKey(server.arg("slot"));
      if (!uploadFailed && slot >= 0) soundMapSet(slot, upName.c_str());
      soundMapReloadUsers(upName.c_str());
    }
    // v7.11: die fuer den Upload freigegebenen Motor-Handles wieder oeffnen.
    restoreSoundHandles(motorMask);
    // v7.16: Cooldown fuer den naechsten Config-Save starten (siehe
    // markSdActivity()/SD_SAVE_COOLDOWN_MS oben) - unabhaengig davon, ob der
    // Upload erfolgreich war oder abgebrochen wurde, es wurde in jedem Fall
    // gerade auf die SD-Karte geschrieben.
    markSdActivity();
  }
}

// Wird einmal aufgerufen, NACHDEM der Upload-Callback oben fertig ist -
// schickt nur noch die JSON-Antwort anhand des in uploadFailed/uploadBytes
// gemerkten Ergebnisses.
void WebServerManager::handleApiSoundUpload() {
  String name = server.arg("name");
  if (!isValidSoundUploadName(name)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"bad_name\"}");
    return;
  }
  if (uploadFailed) {
    server.send(200, "application/json", "{\"ok\":false,\"error\":\"" + uploadErrCode + "\"}");
    return;
  }
  sendJson(server, "{\"ok\":true,\"file\":\"" + name + "\",\"size\":" + String(uploadBytes) + "}");
}

// ── GET /api/soundfiles ───────────────────────────────────────────────────
// v0.12: je Platz (loop, shut, start, 1-N) die zugeordnete Datei, ob sie im
// Sound-Speicher liegt und wie gross sie ist - fuer die Tabs Motor/Sounds.
// Liest ueber stat() (oeffnet keine Datei, braucht keinen Mutex).
void WebServerManager::handleApiSoundFiles() {
  String j = "{\"ok\":true,\"slots\":{";
  for (int i = 0; i < SND_FILE_SLOTS; i++) {
    const char* f = config.Sound_File[i];
    uint32_t size = 0;
    bool exists = soundFileSize(f, size);
    if (i) j += ",";
    j += "\"" + soundMapSlotKey(i) + "\":{\"file\":\"" + jsonEscape(f) + "\",\"exists\":" +
         String(exists ? "true" : "false") + ",\"size\":" + String(size) + "}";
  }
  j += "}}";
  sendJson(server, j);
}

// ── GET /api/soundlib ─────────────────────────────────────────────────────
// v0.12: alle WAV-Dateien im Sound-Speicher, die Zuordnung je Platz und der
// Speicherplatz - fuer den Web-Tab "Speicher".
void WebServerManager::handleApiSoundLib() {
  static SoundFileInfo files[SND_LIST_MAX];
  int n = soundListFiles(files, SND_LIST_MAX);
  String j = "{\"ok\":true,\"maxlen\":" + String((unsigned)SND_NAME_MAX_BASE) +
             ",\"store\":\"" + String(soundStoreName()) + "\"" +
             ",\"total\":" + String((double)soundStoreTotalBytes(), 0) +
             ",\"used\":"  + String((double)soundStoreUsedBytes(), 0) +
             ",\"more\":" + String(n >= SND_LIST_MAX ? "true" : "false") + ",\"files\":[";
  for (int i = 0; i < n; i++) {
    if (i) j += ",";
    j += "{\"name\":\"" + jsonEscape(files[i].name) + "\",\"size\":" + String(files[i].size) + "}";
  }
  j += "],\"slots\":[";
  for (int i = 0; i < SND_FILE_SLOTS; i++) {
    if (i) j += ",";
    j += "{\"key\":\"" + soundMapSlotKey(i) + "\",\"label\":\"" + soundMapSlotLabel(i) +
         "\",\"file\":\"" + jsonEscape(config.Sound_File[i]) + "\"}";
  }
  j += "]}";
  sendJson(server, j);
}

// ── POST /api/soundmap  {"slot":"loop"|"shut"|"start"|"1"..,"file":"name.wav"|""}
// v0.12: Platz neu belegen. Die Datei muss nicht vorhanden sein (Import einer
// Sicherung vor dem Hochladen der Sounds); "" = Platz leer.
void WebServerManager::handleApiSoundMap() {
  if (!server.hasArg("plain")) { sendErr(server); return; }
  const String& body = server.arg("plain");
  char key[8] = "", file[SND_FILE_LEN] = "";
  if (!jsonGetStr(body, "slot", key, sizeof(key))) { sendErr(server); return; }
  int slot = soundMapSlotFromKey(key);
  int vs;
  if (slot < 0 || !jsonFindKey(body, "file", vs)) { sendErr(server); return; }
  jsonGetStr(body, "file", file, sizeof(file));   // "" -> Platz leer
  if (!soundMapSet(slot, file)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"bad_name\"}");
    return;
  }
  sendOk(server);
}

// ── POST /api/sounddelete?name=... ───────────────────────────────────────
// Loescht gezielt eine einzelne Sound-Datei von der SD-Karte (Teil der
// Datei-Verwaltung im Webinterface) - dieselbe Namenspruefung wie beim
// Upload (isValidSoundUploadName()), kein beliebiges Loeschen moeglich. Ein
// geloeschter Sound spielt beim naechsten Aufruf einfach nichts mehr ab
// (OpenWavFile() schlaegt fehl, FileOK bleibt false, siehe XT_I2S_Audio.cpp) -
// kein Absturz, keine Sonderbehandlung an anderer Stelle noetig.
void WebServerManager::handleApiSoundDelete() {
  String name = server.arg("name");
  if (!soundNameOk(name.c_str(), false)) {   // v0.12: jede WAV-Datei im Sound-Speicher
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"bad_name\"}");
    return;
  }

  // v0.17: Loeschschutz. Liegt die Datei noch auf einem Platz, wird sie nur
  // mit force=1 geloescht (Web: "Plaetze leeren und loeschen"). Sonst kommt
  // in_use mit den Plaetzen zurueck, die dann still waeren.
  if (server.arg("force") != "1") {
    String used;
    for (int i = 0; i < SND_FILE_SLOTS; i++)
      if (config.Sound_File[i][0] && strcasecmp(config.Sound_File[i], name.c_str()) == 0) {
        if (used.length()) used += ", ";
        used += soundMapSlotLabel(i);
      }
    if (used.length()) {
      server.send(409, "application/json",
                  "{\"ok\":false,\"error\":\"in_use\",\"used\":\"" + jsonEscape(used.c_str()) + "\"}");
      return;
    }
  }

  // v7.09: wie beim Upload erst das evtl. gerade laufende Sound-Objekt
  // schliessen (siehe soundObjectFor()) - sonst schlaegt das Loeschen eines
  // aktiv im Loop-Modus abgespielten Sounds (offenes Datei-Handle) unnoetig
  // fehl. Muss VOR dem eigenen sdMutexTake() passieren, da UnLoadWavFile()/
  // LoadWavFile() den (nicht rekursiven) SD-Mutex selbst nehmen - sonst
  // Deadlock.
  soundMapCloseUsers(name.c_str());   // v0.12: alle Plaetze mit dieser Datei
  // v7.11: wie beim Upload zusaetzlich die ungenutzten Motor-Handles
  // freigeben (siehe releaseIdleSoundHandles()) - ebenfalls VOR dem eigenen
  // sdMutexTake(), da UnLoadWavFile()/LoadWavFile() den Mutex selbst nehmen.
  uint32_t motorMask = releaseIdleSoundHandles(nullptr);

  if (!sdMutexTake(3000)) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"sd_busy\"}");
    soundMapReloadUsers(name.c_str()); // vorherigen Zustand wiederherstellen
    restoreSoundHandles(motorMask);
    return;
  }
  bool existed = soundFS().exists("/" + name);
  bool ok = !existed || soundFS().remove("/" + name);
  sdMutexGive();

  // Mutex ist jetzt frei - LoadWavFile() darf ihn gefahrlos selbst nehmen.
  // Erfolgreich geloescht: OpenWavFile() findet die Datei nicht mehr und
  // setzt FileOK=false. Loeschen fehlgeschlagen: die alte Datei besteht
  // weiter, also neu laden statt stumm zu bleiben.
  // v0.12: geloescht -> die Plaetze mit dieser Datei werden leer;
  // fehlgeschlagen -> alte Datei besteht weiter, Motor-Plaetze neu laden.
  if (ok) soundMapClearUsers(name.c_str());
  else    soundMapReloadUsers(name.c_str());
  restoreSoundHandles(motorMask);
  // v7.16: siehe Kommentar bei markSdActivity() - gilt fuer Loeschen genauso
  // wie fuer Upload.
  markSdActivity();

  if (ok) {
    sendJson(server, "{\"ok\":true,\"file\":\"" + name + "\",\"existed\":" + String(existed ? "true" : "false") + "}");
  } else {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"sd_delete\"}");
  }
}

// ── POST /api/wifi_enable  {"on":true/false} ─────────────────────────────
// Manueller WLAN-Schalter (Web-Tab "WiFi", entspricht Lua-Feld 174) -
// schaltet enableAP()/disableAP() (siehe weiter oben, kurz nach begin())
// sofort, OHNE die Konfiguration zu aendern oder das Modul neu zu starten.
// Bildet nur den aktuellen Laufzeit-Zustand ab - das Boot-Verhalten
// (BOOT-Taste, siehe pins.h) bleibt unberuehrt.
void WebServerManager::handleApiWifiEnable() {
  bool on = false;
  if (server.hasArg("plain")) {
    const String& body = server.arg("plain");
    on = body.indexOf("\"on\":true") >= 0 || body.indexOf("\"on\": true") >= 0 || body.indexOf("\"on\":1") >= 0;
  }
  if (on) {
    enableAP();
    sendJson(server, "{\"ok\":true,\"active\":true}");
  } else {
    // Antwort ZUERST senden und explizit flushen, DANACH erst den AP
    // abschalten - sonst wuerde die eigene HTTP-Antwort evtl. nicht mehr
    // ankommen, weil die Verbindung, ueber die sie laeuft, mitten im Senden
    // wegfaellt (dieselbe Reihenfolge wie beim Neustart nach einem OTA-
    // Update, siehe RC_Common/web_common.cpp).
    sendJson(server, "{\"ok\":true,\"active\":false}");
    server.client().flush();
    delay(200);
    disableAP();
  }
}

// ── GET /api/debug ────────────────────────────────────────────────────────
// Live-Daten: BUS-Kanäle, WAV-Status, S.Port.
// v0.07: haengt alle Dateien unter "dir" als {"n":Pfad,"s":Bytes} an "j" an
// (eine Unterordner-Ebene, z. B. /backup, max. 32 Eintraege). Nur innerhalb
// eines sdMutexTake()-Fensters aufrufen.
static void appendFsFiles(String& j, const String& dir, uint8_t depth, uint8_t& count) {
  File d = soundFS().open(dir);
  if (!d || !d.isDirectory()) return;
  File f = d.openNextFile();
  while (f && count < 32) {
    String path = String(f.path());
    if (f.isDirectory()) {
      if (depth == 0) { f.close(); appendFsFiles(j, path, 1, count); }
      else f.close();
    } else {
      if (count) j += ",";
      j += "{\"n\":\"" + jsonEscape(path.c_str()) + "\",\"s\":" + String((uint32_t)f.size()) + "}";
      count++;
      f.close();
    }
    f = d.openNextFile();
  }
  if (f) f.close();
  d.close();
}

void WebServerManager::handleApiDebug() {
  String j = "{";

  // BUS-Kanäle 1-16
  j += "\"channels\":[";
  for (int i = 0; i < 16; i++) { if (i) j += ","; j += String(channel_output[i]); }
  j += "],";

  // WAV-Dateistatus - v0.07: ob die Datei im Flash liegt (und wie gross),
  // nicht mehr FileOK. FileOK ist nur true, solange der Sound GEOEFFNET ist,
  // und Sound 1-4 werden erst beim Ausloesen geoeffnet - die Liste zeigte
  // deshalb "fehlt", obwohl die Datei vorhanden war.
  // Dazu "fsfiles": ALLE Dateien im Flash (Sounds, Backups, evtl. Reste),
  // damit sichtbar ist, was den Platz belegt.
  // v0.12: je Platz die zugeordnete Datei ("Sound 2: Horn.wav")
  bool haveFs = sdMutexTake(1000);
  j += "\"wav\":[";
  for (int i = 0; i < SND_FILE_SLOTS; i++) {
    const char* f = config.Sound_File[i];
    uint32_t size = 0;
    bool exists = soundFileSize(f, size);
    if (i) j += ",";
    j += "{\"n\":\"" + soundMapSlotLabel(i) + ": " + (f[0] ? jsonEscape(f) : String("(leer)")) +
         "\",\"e\":" + String(exists ? 1 : 0) + ",\"s\":" + String(size) + "}";
  }
  j += "],";
  j += "\"fsfiles\":[";
  if (haveFs) {
    uint8_t count = 0;
    appendFsFiles(j, "/", 0, count);
  }
  j += "],";
  if (haveFs) sdMutexGive();

  // v0.06: Speicherbelegung (Bytes), Anzeige im Tab Debug
  MemInfo m = memInfoRead();
  j += "\"mem\":{";
  j += "\"app_used\":"   + String(m.appUsed)   + ",";
  j += "\"app_size\":"   + String(m.appSize)   + ",";
  j += "\"fs_used\":"    + String(m.fsUsed)    + ",";
  j += "\"fs_size\":"    + String(m.fsSize)    + ",";
  j += "\"heap_free\":"  + String(m.heapFree)  + ",";
  j += "\"heap_min\":"   + String(m.heapMin)   + ",";
  j += "\"heap_size\":"  + String(m.heapSize)  + ",";
  j += "\"psram_free\":" + String(m.psramFree) + ",";
  j += "\"psram_size\":" + String(m.psramSize) + "},";

  // S.Port Live-Daten
  // Der AKTIVE (Boot-)Wert, nicht der evtl. schon geaenderte, aber noch
  // nicht neu gestartete config.PortB_Role.
  j += "\"portb_role\":" + String(PortB_Role_boot) + ",";
  j += "\"portc_role\":" + String(PortC_Role_boot) + ",";
  if (leakIsActive()) j += leakStatusJson() + ",";   // v0.21: Leckagesensor (RC_Common)
  j += "\"sport_active\":" + String(sportLipoIsActive() ? "true" : "false") + ",";
  j += "\"sport\":{";
  j += "\"total_v\":"  + String(sportGetTotalVoltage(), 2)      + ",";
  j += "\"min_cell\":" + String(sportGetMinCell(), 3)           + ",";
  j += "\"cells\":"    + String(sportGetTotalCells())           + ",";
  j += "\"soc\":"      + String(sportCalcSoC(sportGetMinCell()))+ ",";
  // Diagnose-Zaehler (Learning aus ESP32-GPS-Telemetry): machen sichtbar,
  // OB ueberhaupt Bytes/Polls/CRC-gueltige Frames ankommen, statt nur
  // online/offline zu zeigen.
  j += "\"raw_bytes\":"    + String(sportGetRawBytesRx())      + ",";
  j += "\"polls_sent\":"   + String(sportGetPollsSent())       + ",";
  j += "\"valid_frames\":" + String(sportGetValidFrames())     + ",";
  j += "\"crc_errors\":"   + String(sportGetCrcErrors())       + ",";
  j += "\"no_response\":"  + String(sportGetNoResponseCount()) + ",";
  char lastPollHex[5];
  snprintf(lastPollHex, sizeof(lastPollHex), "0x%02X", sportGetLastPollId());
  j += "\"last_poll_id\":\"" + String(lastPollHex) + "\",";
  j += "\"packs\":[";
  for (uint8_t i = 0; i < 2; i++) {
    if (i) j += ",";
    j += "{\"online\":"  + String(lipoSensor[i].online ? "true" : "false") + ",";
    j += "\"cells\":"    + String(lipoSensor[i].cellCount)      + ",";
    j += "\"total\":"    + String(lipoSensor[i].totalVoltage, 2)+ ",";
    j += "\"min\":"      + String(lipoSensor[i].minCell, 3)     + ",";
    j += "\"cv\":[";
    for (uint8_t c = 0; c < 6; c++) {
      if (c) j += ",";
      j += String(lipoSensor[i].cellVoltage[c], 3);
    }
    j += "]}";
  }
  j += "]}";

  // GPS-Status (Rolle GPS auf Port B oder C)
  j += ",\"gps\":{";
  j += "\"active\":" + String(gpsIsActive() ? 1 : 0) + ",";
  j += "\"speed\":"  + String(gpsGetSpeedKmh(), 1) + ",";
  j += "\"sats\":"   + String(gpsGetSatellites())  + ",";
  j += "\"fix\":"    + String(gpsHasFix() ? 1 : 0)  + ",";
  j += "\"baud\":"   + String(gpsGetBaud()) + ",";               // v0.03: Baudrate "Auto"
  j += "\"auto\":"   + String(gpsBaudAuto() ? 1 : 0) + ",";
  j += "\"locked\":" + String(gpsBaudLocked() ? 1 : 0) + ",";
  j += "\"pinConflict\":" + String(gpsPinConflict ? 1 : 0);
  j += "}";

  // CRSF-Diagnosezaehler (nur relevant bei RC-System==4, aber immer gefuellt)
  j += ",\"crsf_diag\":{";
  j += "\"raw_bytes\":"     + String(crsf.getRawBytesRx())  + ",";
  j += "\"valid_frames\":"  + String(crsf.getValidFrames()) + ",";
  j += "\"crc_errors\":"    + String(crsf.getCrcErrors())   + ",";
  j += "\"device_pings\":"  + String(crsf.getDevicePings()) + ",";
  j += "\"param_reads\":"   + String(crsf.getParamReads())  + ",";
  j += "\"param_writes\":"  + String(crsf.getParamWrites());
  j += "}";

  // WLAN-Live-Status - AP gerade aktiv? RC-Signal gerade da? (fuer die
  // Karte "WLAN jetzt" im Web-Tab "WiFi", siehe renderWifiLiveStatus()).
  j += ",\"wifi\":{";
  j += "\"active\":" + String(WebServerManager::isApActive() ? "true" : "false") + ",";
  j += "\"bus_ok\":" + String(BUS_OK ? "true" : "false");
  j += "}";

  j += "}";
  sendJson(server, j);
}

// ── POST /api/sound ───────────────────────────────────────────────────────
// Sound-Test:      {"id":1,"test":true}
// Config schreiben: {"id":1,"source":70,"vol":100,"mode":0}
// Motor (id=0):    {"id":0,"speed_src":1,"motor_mode":0,"rpm_min":100,...}
void WebServerManager::handleApiSound() {
  if (!server.hasArg("plain")) { sendErr(server); return; }
  const String& body = server.arg("plain");

  int id = -1;
  // Grenze ist RCSOUND_NUM_SLOTS-1 (25 Sounds insgesamt, Index 0 = Motor).
  if (!jsonGetInt(body, "id", id) || id < 0 || id > RCSOUND_NUM_SLOTS - 1) { sendErr(server); return; }

  bool changed = false;
  int  v;

  if (body.indexOf("\"test\":true") >= 0) Sound_on_web[id] = true;

  // Ein Rohwert, den einTyp() (ESP32_Sound_Mini_S3.ino) nicht als gueltig erkennt
  // (z.B. aus einer alten Konfigurationsdatei mit einem inzwischen
  // entfallenen Wertebereich), wird auf 999 (Deaktiviert) zurueckgesetzt -
  // siehe isValidEinSource(). Greift auch bei jedem Konfigurations-Import.
  if (jsonGetInt(body, "source", v)) {
    if (!isValidEinSource(v)) {
      Serial.printf("[API] Sound %d: ungueltiger Quellwert %d abgelehnt -> auf Deaktiviert (999) gesetzt.\n", id, v);
      v = 999;
    }
    config.Source_Start_Sound[id] = v;                    changed = true;
  }
  if (jsonGetInt(body, "vol",    v)) { config.Volumen_Sound[id]       = constrain(v,0,200);  changed = true; }
  if (jsonGetInt(body, "mode",   v)) { config.Mode_Sound[id]          = constrain(v,0,2);    changed = true; }

  if (id == 0) {  // Motor-Parameter
    if (jsonGetInt(body, "speed_src",  v)) { config.Source_Speed_Sound_0  = v;                     changed = true; }
    if (jsonGetInt(body, "motor_mode", v)) { config.throttle_mode          = constrain(v,0,1);     changed = true; }
    if (jsonGetInt(body, "toggle",     v)) { config.engine_on_toggle       = constrain(v,0,1);     changed = true; }
    if (jsonGetInt(body, "rpm_min",    v)) { config.Min_Speed_Sound_0      = constrain(v,0,200);   changed = true; }
    if (jsonGetInt(body, "rpm_max",    v)) { config.Max_Speed_Sound_0      = constrain(v,100,600); changed = true; }
    if (jsonGetInt(body, "shutdown_s", v)) { config.shutdowndelay          = constrain(v,0,60);    changed = true; }
    if (jsonGetInt(body, "ramp",       v)) { config.throttle_ramp          = constrain(v,0,50);    changed = true; }
    if (jsonGetInt(body, "deadband",   v)) { config.throttle_dead_band     = constrain(v,0,50);    changed = true; }
  }

  if (changed) markDirty();
  sendOk(server);
}

// ── Haupt-Request-Handler ────────────────────────────────────────────────
// Alle GET-Requests landen hier (onNotFound + on("/"))
void WebServerManager::handleRequest() {
  const String uri = server.uri();

  // ── Navigation ────────────────────────────────────────────────────────
  if (uri == "/next" || server.hasArg("next"))      { Menu++; }
  if (uri == "/back" || server.hasArg("back"))      { Menu--; }
  if (server.hasArg("menu"))  { Menu = server.arg("menu").toInt(); }
  // Menu kommt roh aus ?menu=... - safeMenu begrenzt ihn auf einen gueltigen
  // Index in Sound_on_web[] (Groesse RCSOUND_NUM_SLOTS), BEVOR er hier
  // benutzt wird, damit ein beliebiger Client-Wert nicht ausserhalb des
  // Arrays schreiben kann.
  uint8_t safeMenu = (uint8_t)constrain(Menu, 0, RCSOUND_NUM_SLOTS - 1);
  if (uri == "/Sound/on")  { Sound_on_web[safeMenu] = true; }
  // v7.16: kein sofortiges saveConfigForce() mehr hier (siehe Kommentar bei
  // handleApiConfigPost()) - nur noch markDirty(), der eigentliche Schreib-
  // vorgang laeuft ueber die debounced+cooldown-geschuetzte Pruefung in
  // loop().
  if (uri == "/save")      { markDirty(); }

  // safeMenu ist bereits oben bei "/Sound/on" berechnet (siehe dort) und
  // wird fuer die Array-Zugriffe unten (Volumen_Sound[safeMenu] etc.)
  // verwendet - NICHT das unbegrenzte Menu selbst, das ausserhalb der
  // Arrays liegen koennte (Speicherkorruption bei z.B. "?menu=99&...").

  // ── Numerische Parameter (alle via /?KEY=VAL& ) ───────────────────────
  // Dieselben Grenzen wie in handleApiSound()/handleApiConfigPost() - anders
  // als die moderne /api/*-Route liefen diese Legacy-Parameter sonst
  // ungeprueft per toInt() (ungueltige Quellen oder negative Lautstaerken
  // waeren moeglich).
  // WebServer.h: server.arg("KEY") liefert den Wert, server.hasArg() prüft Existenz
  if (server.hasArg("VolumenSound"))         { config.Volumen_Sound[safeMenu]      = constrain(server.arg("VolumenSound").toInt(),0,200);      markDirty(); }
  if (server.hasArg("Drehzahlmin"))          { config.Min_Speed_Sound_0            = constrain(server.arg("Drehzahlmin").toInt(),0,200);       markDirty(); }
  if (server.hasArg("Drehzahlmax"))          { config.Max_Speed_Sound_0            = constrain(server.arg("Drehzahlmax").toInt(),100,600);     markDirty(); }
  if (server.hasArg("shutdowndelay"))        { config.shutdowndelay                = constrain(server.arg("shutdowndelay").toInt(),0,60);      markDirty(); }
  if (server.hasArg("MotorMODE"))            { config.throttle_mode                = constrain(server.arg("MotorMODE").toInt(),0,1);           markDirty(); }
  if (server.hasArg("MotorOnToggle"))        { config.engine_on_toggle             = constrain(server.arg("MotorOnToggle").toInt(),0,1);       markDirty(); }
  if (server.hasArg("SoundON"))              { config.Source_Start_Sound[safeMenu] = server.arg("SoundON").toInt();                            markDirty(); }
  if (server.hasArg("SoundSPEED"))           { config.Source_Speed_Sound_0         = server.arg("SoundSPEED").toInt();                         markDirty(); }
  if (server.hasArg("MODULADRESSE"))         { config.modul_adress                 = constrain(server.arg("MODULADRESSE").toInt(),0,20);       markDirty(); }
  if (server.hasArg("SportPollID0"))         { config.sport_poll_id[0]             = (uint8_t)strtol(server.arg("SportPollID0").c_str(), nullptr, 16); markDirty(); }
  if (server.hasArg("SportPollID1"))         { config.sport_poll_id[1]             = (uint8_t)strtol(server.arg("SportPollID1").c_str(), nullptr, 16); markDirty(); }
  if (server.hasArg("SoundMODE"))            { config.Mode_Sound[safeMenu]         = constrain(server.arg("SoundMODE").toInt(),0,2);           markDirty(); }
  if (server.hasArg("ThrottleRamp"))         { config.throttle_ramp                = constrain(server.arg("ThrottleRamp").toInt(),0,50);       markDirty(); }
  if (server.hasArg("ThrottleDeadBand"))     { config.throttle_dead_band           = constrain(server.arg("ThrottleDeadBand").toInt(),0,50);   markDirty(); }

  // ── String-Parameter (URL-dekodiert) ─────────────────────────────────
  if (server.hasArg("WiFi_SSID")) {
    valueString = urlDecode(server.arg("WiFi_SSID"));
    strncpy(config.WiFi_SSID, valueString.c_str(), sizeof(config.WiFi_SSID)-1);
    config.WiFi_SSID[sizeof(config.WiFi_SSID)-1] = '\0'; markDirty();
  }
  if (server.hasArg("WiFi_Password")) {
    valueString = urlDecode(server.arg("WiFi_Password"));
    strncpy(config.WiFi_Password, valueString.c_str(), sizeof(config.WiFi_Password)-1);
    config.WiFi_Password[sizeof(config.WiFi_Password)-1] = '\0'; markDirty();
  }
  if (server.hasArg("WiFi_IP")) {
    valueString = urlDecode(server.arg("WiFi_IP"));
    strncpy(config.WiFi_IP, valueString.c_str(), sizeof(config.WiFi_IP)-1);
    config.WiFi_IP[sizeof(config.WiFi_IP)-1] = '\0'; markDirty();
  }
  if (server.hasArg("Device_Name")) {
    valueString = urlDecode(server.arg("Device_Name"));
    strncpy(config.Device_Name, valueString.c_str(), sizeof(config.Device_Name)-1);
    config.Device_Name[sizeof(config.Device_Name)-1] = '\0'; markDirty();
  }

  Menu = constrain(Menu, 0, 12);

  // HTML direkt aus Flash senden – 0 Bytes RAM, sofortiger TTFB
  server.sendHeader("Content-Encoding", "gzip");   // v0.21
  server.send_P(200, "text/html", (const char*)RCSOUND_HTML_GZ, RCSOUND_HTML_GZ_LEN);
}

// ── HTML-Seitenaufbau ────────────────────────────────────────────────────
