# RC_Common

Gemeinsame Basis aller ESP32-Firmwaren (RC-Multiswitch C3/S3, Multiswitch Basis V2/V3/TXRX, Soundmodul Basis, Soundmodul Mini S3). Jedes Projekt trägt eine **identische Kopie** dieses Ordners, es gibt keine externe Abhängigkeit:

| Projekt | Ordner |
|---|---|
| RC-Multiswitch-ESP32-C3 / -S3 | `firmware/RC_Multiswitch/src/RC_Common/` |
| ESP32-Multiswitch-Basis V2 / V3 / TXRX | `MultiSwitch_ESP32*/src/RC_Common/` |
| ESP32-Sound-Basis | `src/ESP32-RC-Sound/src/RC_Common/` |
| ESP32-Sound-Mini-S3 | `firmware/src/RC_Common/` |

**Regel:** Änderungen nur gemeinsam in allen Kopien und `RC_COMMON_VERSION` in `rc_common.h` hochzählen. `MANIFEST.sha256` listet die Prüfsummen aller Dateien, die CI prüft jede Kopie damit (`sha256sum -c MANIFEST.sha256` im Ordner). Gleiche Version heißt gleicher Inhalt.

## Inhalt

| Datei | Inhalt |
|---|---|
| `CRSF_ESP32/` | CRSF-Bibliothek 1.2.4 mit Router für die Modulkette (eigene README) |
| `uart_roles.*` | Rollen der Zusatz-UARTs, überall gleich nummeriert: 0 Aus, 1 CRSF, 2 S.Port, 3 GPS, 4 Raw. Baudratenliste mit „Auto“, Umrechnung alter NVS-Werte |
| `uart_ports.*` | Startet Port B/C nach Rolle (CRSF-Router, S.Port, GPS, Raw), erkennt doppelte Rollen, sendet die Telemetrie |
| `sport_bus.*` | FrSky S.Port Master (bis 1.10.0 `sport_lipo.*`): alle Sensoren am Bus → CRSF (Zellen, GPS, Vario, FAS, RPM, Temperatur, Airspeed) |
| `gps_speed.*` | NMEA-GPS → CRSF-GPS-Telemetrie und Geschwindigkeit |
| `gps_autobaud.*` | Baudrate „Auto“ für GPS: Suche 9600/115200/38400/57600/19200, Umstellung auf 115200 und 10 Hz (CASIC/ATGM336H und u-blox M8/M9/M10), neue Suche nach 3 s ohne Daten |
| `lua_menu.*` | Lua-Parametermenü als Tabelle (Vorbild G030/WMuCpp), Felder per `view()` umbenennbar, sperrbar und ausblendbar |
| `settings_common.*` | Gemeinsame NVS-Schlüssel (WLAN, Moduladresse, Failsafe, UART-Rollen) mit einmaliger Übernahme der alten Schlüssel |
| `wifi_failsafe.h` | WLAN schaltet sich ohne RC-Signal nach Timeout ein (nie automatisch aus) |
| `wifi_ap.h` | WLAN-AP stabil für Windows (`rcApDhcpOhneRouter()`: DHCP ohne Router/DNS) und Seiten mit Zeitlimit senden (`rcSendPage()`, `rcSendWithBudget()`), seit 1.10.2 |
| `status_led.*` | Status-LED, gleiches Schema in allen Modulen (seit 1.4.0). RGB-LED: grün langsam = OK, rot schnell = Failsafe/kein RC-Link, rot Aufblitzen = kein Signal, blau Doppelblitz = Adresskonflikt, gelb Doppelblitz = sonstiger Konfigurationsfehler, violett statt grün/rot = WLAN an, blau blinkend = BOOT-Fenster. Farbfolge RGB/GRB umschaltbar. Einfache LED: langsam, schnell, aus, Doppelblitz |
| `web_common.*` | Gemeinsamer WebUI-Kern: OTA-Upload `/api/otaupdate`, `/rc_common.js` (Rollen, Baudraten, OTA-Upload, Flash-Backups, Fehlertexte), `/api/uartroles` |
| `config_backup.*` | Einstellungs-Backups im Flash (LittleFS, Partition `spiffs`): `/api/backup/list`, `save`, `get`, `delete`, je 5 von Hand und 3 automatisch (vor Import und Firmware-Update). Inhalt wie beim Export als Datei, das Projekt liefert ihn. Nur aktiv, wenn das Projekt `cfgBackupRegister()` aufruft |
| `leak_sensor.*` | Leckagesensor an Port B/C (Rolle „Leck“, seit 1.8.0): Fühler an RX und GND, Versorgung ohne VCC (interner Pull-up) oder über TX, Spannungsschwelle, Alarm und CRSF-Telemetrie; NVS, Lua-Felder, Web-JSON für alle Projekte |
| `funk_link.*` | Module per Funk verbinden (ESP-NOW, seit 1.5.0, nur ESP32). `FunkLink` ist ein `Stream`: die Zentrale (Modul am Empfänger) hängt ihn als Router-Port D an (`crsf.attach_funk_stream()`), ein Teilnehmer liest CRSF daraus statt vom Kabel (`crsf.attach_stream()`). Paketformat wie Funk-Brücke v0.1.9, Unicast mit Quittung, Ping mit Name, Rolle, CRSF-Adresse und Fähigkeiten; seit 1.10.0 Bündel, ELRS-Link-Status und Selbstheilung; seit 1.11.0 Rolle `FUNK_WM` (Teilnehmer an Wilhelm Meiers ESP-NOW-Master, `funk_wm.h`). `/api/funk`, `/api/funk/reset`, NVS `fkid fkch fkpwr fkrate fkback fkuid` |
| `factory_reset.*` | Werkseinstellung (seit 1.7.0): löscht die NVS-Namensräume des Projekts bis auf Hardware-Schlüssel (Platine, LED-Pin), legt vorher eine Rückhol-Kopie an (`rb_<name>`), startet neu. Auslösen per Web (`/api/factory`, `/api/factory/reset?sounds=1`, `/api/factory/undo`, `rcFactoryCard()` in `/rc_common.js`), Lua (`FactoryLuaConfirm`: „Sicher?“, dann innerhalb 10 s „JA, jetzt“) und BOOT-Taste im Betrieb (`FactoryButton`: Loslassen nach 2–5 s = WLAN, 10–15 s = Reset, über 15 s = Abbruch) |
| `tests/` | Host-Tests mit Unity, laufen ohne ESP32: `sh RC_Common/tests/run_tests.sh` |

## Gemeinsame NVS-Schlüssel

Im Namensraum des jeweiligen Projekts: `ssid pass wip dnam madr wfauto wftmo wfalways u1role u1baud u2role u2baud rcc`. Fehlt `rcc`, liest die Firmware einmalig die alten Schlüssel (`ip mod_adr wauto watout walways pbrole pcrole gpsbaud pbmode pbbaud pcmode pcbaud pcgps`) und schreibt die neuen. Die alten bleiben stehen, damit eine ältere Firmware nach dem Zurückspielen ihre Werte noch findet.

## Versionen

| RC_Common | CRSF_ESP32 | Änderung |
|---|---|---|
| 1.0.0 | 1.1.0 | Erste gemeinsame Basis (Schritte 1–9 des Firmware-Vergleichs vom 21.10.2026) |
| 1.1.0 | 1.1.0 | GPS-Baudrate „Auto“ (wie Betaflight/INAV): Eintrag 0 der Baudratenliste, Vorgabe für die Rolle GPS. Bei „Auto“ nehmen die anderen Rollen ihre Protokoll-Baudrate. Alte GPS-Einstellungen werden bei der Übernahme auf „Auto“ gesetzt. `rcFillBaud()` in `/rc_common.js` |
| 1.2.0 | 1.1.0 | Einstellungs-Backups im Flash (`config_backup.*`, `rcBackup*()` in `/rc_common.js`). `rcOtaUpload()` nimmt einen optionalen Schritt vor dem Upload (automatisches Backup) |
| 1.2.1 | 1.1.0 | Lua: lange Auswahlfelder (über 55 Byte) werden Chunk für Chunk beantwortet, wie vom Sender angefragt. Außerdem hatte jeder Chunk ein überzähliges Byte vor der CRC. Vorher kam immer Chunk 0, solche Felder und ihr Ordner erschienen im ELRS-Lua nicht. Zuerst im CRSF-Router S3 (v0.3.4), die anderen Kopien folgen |
| 1.2.2 | 1.1.1 | Adresskonflikt mit Port: `getDuplicatePorts()` (Bit 0 = B, Bit 1 = C), rein additiv. Zuerst im CRSF-Router S3 (v0.3.6), die anderen Kopien folgen |
| 1.3.0 | 1.1.1 | Lua: Felder ausblenden. `LuaView.hidden` (in `view()` setzen) schickt das Feld mit Bit 7 im Datentyp (CRSF „hidden“), `CRSF::setNextParamHidden()`. Typ und Feld-ID bleiben, das ELRS-Lua lädt das Feld nach Änderungen im selben Ordner neu und blendet es wieder ein. Ein Lua ohne diese Kennung zeigt alles wie bisher. Enthält 1.2.1 und 1.2.2. Außerdem laufen CRSF_ESP32 und `lua_menu.*` ohne ESP32 (RP2350): `init_crsf()`/`init_router()` und `StatusLed` nur bei `ESP32`, `<initializer_list>` in `crsf_platform.h`. Der RP2350-Router trägt damit einen unveränderten Auszug. Zuerst im RC-Multiswitch-Sound-S3 (v1.05/v1.06), dann in allen Kopien |
| 1.4.0 | 1.1.1 | Einheitliche Status-LED: `statusLedLook()` liefert Farbe und Muster (Farben wie beim CRSF-Router, „kein Signal“ jetzt rot Aufblitzen 100/900 ms statt aus), `StatusLed::update(mode, now, dupAddress, wifiOn)`, `setRgbOrder()` für LEDs mit RGB-Folge (ESP32-S3-Zero), `showBootWindow()`/`statusLedBootOn()` für das BOOT-Fenster. Einfache LEDs unverändert. Zuerst im RC-Multiswitch-Sound-S3, gleichzeitig in allen Kopien |

| 1.6.0 | 1.2.1 | S.Port-Sensoren einstellbar: `sportPollOptions()`/`sportPollToIndex()`/`sportPollFromIndex()` (Physical ID 1–28 mit Poll-Byte) und Zellen-Quelle `sportSourceOptions()`/`sportSourceBase()` (1+2 … 15+16) in `uart_roles.*`, `sportLipoUseSourceIndex()` in `sport_lipo.*`. So stören sich LiPo-Sensoren an mehreren Modulen nicht mehr (EdgeTX unterscheidet die Zellen nach Quelle). `/rc_common.js`: `RC_SPORT_IDS`, `RC_SPORT_POLL`, `RC_SPORT_SRC`, `rcFillSportId()`. Werkseinstellung unverändert (A1/22, Quelle 1+2) |
| 1.12.2 | 1.2.4 | `funk_link`: Bindephrase getrennt nach Betriebsart: `uid`/`uidSet` (NVS `fkuid`) nur noch fuer den WM-Master, neue `ownUid`/`ownUidSet` (NVS `fkouid`) fuer Zentrale/Teilnehmer. Vorher galt eine WM-Phrase nach dem Zurueckstellen auch im eigenen Funk, und das Modul fand Zentrale/Link ohne Phrase nicht mehr. Helfer `funkSetPhraseUid()`, `funkPhraseSet()`, `funkUidText(c, out, wm)`. Eine bisher gespeicherte Phrase bleibt die WM-Phrase |
| 1.12.1 | 1.2.4 | `funk_link`: WM-Master-Kanalsuche nur bei ausgeschaltetem WLAN des Moduls (vorher sprang der AP alle 250 ms mit, sobald kein Gast angemeldet war); bei eingeschaltetem WLAN bleibt das Modul auf dem Startkanal, der dann zum Master passen muss. `begin()` bricht bei WM ohne Bindephrase vor WLAN-STA/ESP-NOW/Queue ab (spart ~47 KB) |
| 1.12.0 | 1.2.4 | `funk_link`/`funk_bundle.h`: eigener Funk (Zentrale, Teilnehmer, CRSF-Link) optional mit Bindephrase statt Kennung. Ist eine Phrase eingetragen (`FunkConfig.uidSet`, NVS `fkuid`, dieselbe wie für den WM-Master), sendet das Modul Paketkopf Version 2 mit der 6-Byte-UID (MD5 wie ELRS) und nimmt nur Pakete mit derselben UID an; ohne Phrase bleibt Version 1 mit Kennung. `funkWriteHdr()`/`funkCheckHdr()`, Host-Test `test_hdr_v2` |
| 1.11.1 | 1.2.4 | `funk_wm.h`: versteht auch Protokoll v6 von Wilhelms ESP-NOW-Master (ELRS-Fork ab 2026-12-25) und antwortet in der Version des Masters (v5 bleibt). v6: Flag-Bits 1–3 geprüft, Suche „nur Steuer-Slaves“ und Abfragen an den Steuer-Platz 3 (PC-Bridge) werden ignoriert. Host-Test `test_v6` |
| 1.11.0 | 1.2.4 | `funk_wm.h` + Rolle `FUNK_WM` in `funk_link`: Teilnehmer am ESP-NOW-Master von Wilhelm Meier (ELRS-Fork `-DWMESPNOW`, Protokoll v5). Bindungs-UID aus der ELRS-Bindephrase (eigene MD5, NVS `fkuid`), Kanalsuche 1–13, Antwort 200 µs nach jeder Abfrage aus eigener Task mit `esp_timer`, Failsafe nach 100 ms bzw. bei „Kanäle ungültig“, ESP-NOW-Neustart nach 100 ms ohne Quittung. Host-Test `test_funk_wm.cpp`. Zuerst im RC-Multiswitch v5.19 (Pilot) |
| 1.10.2 | 1.2.4 | `wifi_ap.h`: DHCP des AP ohne Router und DNS, damit Windows 10/11 nicht nach einigen Minuten trennt (das Modul galt als Weg ins Internet); Seiten nicht blockierend mit 3 s Zeitlimit senden (vorher bis 17 s Hänger bei `errno 11`). Zuerst in der Sound-Basis v7.46, auf Hardware getestet |
| 1.10.1 | 1.2.4 | Aufräumen ohne neue Funktion: `sport_lipo.*` heißt jetzt `sport_bus.*` (macht seit 1.9.0 den ganzen S.Port-Bus; Funktionsnamen bleiben), Reste des alten Diagnose-Sweeps (`SPORT_DEBUG_PROBE`) entfernt, Texte „beide Packs/Sensor 1/2“ angepasst. CRSF_ESP32 1.2.4: rund 300 Zeilen ungenutzter Code und auskommentierte Debug-Ausgaben entfernt |
| 1.10.0 | 1.2.3 | Funk (`funk_link`, Ideen aus Wilhelm Meiers ESP-NOW v5): **Bündel** `PKT_BUNDLE` (mehrere CRSF-Frames je Funkpaket, Kanal-Frame schickt sofort, sonst nach 3 ms; nur an Gegenstellen, die im Ping `caps` Bit 0 melden, ältere bekommen weiter ein Paket je Frame), **ELRS-Link-Status** (Zentrale wertet die Link-Statistik 0x14 aus und schickt ihn in jedem Bündel mit, Teilnehmer gibt bei „Link weg“ keine Kanäle mehr aus), **Selbstheilung** (keine Sende-Quittung 200 ms oder 50 Sendefehler hintereinander = ESP-NOW-Neustart). `/api/funk`: `elrs`, `restarts`, `bundles_out/in`, `elrs_drop`, je Gegenstelle `bundle`. Neue Datei `funk_bundle.h` (ohne ESP32, Host-Test `test_funk.cpp`, Kopie im ESP32_ESP-NOW_CRSF-Link) |
| 1.9.3 | 1.2.3 | S.Port komplett in allen Modulen: `sportPackPoll()` (Poll-Byte je Pack für die Web-Listen), `/rc_common.js` mit `rcSportBusRows()` und `rcSportScanRows()` (Telemetrie aus dem S.Port und Bus-Scan als Zeilen für jede Debug-Seite) |
| 1.9.2 | 1.2.3 | S.Port: `sportGetValidFrames()` zählt alle CRC-gültigen Frames (GPS usw.), nicht nur Zellen. Zuerst in der Sound-Basis (v7.42) |
| 1.9.1 | 1.2.3 | S.Port: T2 (0x0410) von der GPS-ID (ab Werk 0x83, sonst die ID mit 0x08xx-Daten) ist die Satellitenzahl (Wert = Sat*10 + Fix, ArduPilot/iNav-Konvention) und geht ins CRSF-GPS statt als Temperatur. Zuerst in der Sound-Basis (v7.41) |
| 1.9.0 | 1.2.3 | S.Port komplett: `sport_decode.h` (Data-IDs → CRSF, Host-Test), der Master pollt jede antwortende ID laufend; jeder weitere FLVSS bekommt einen eigenen Pack (bis 6, Quelle Basis+Pack), S.Port-GPS → CRSF 0x02 mit Vorrang vor NMEA (`sportGpsFresh()`), Vario 0x09, FAS 0x08, Drehzahl 0x0C, Temperatur T1/T2 0x0D (Quelle 10), Fahrtmesser 0x0A; Telemetrie reihum höchstens 2 Frames je 100 ms (`sportSendBusTelemetry()`), Web `sportBusJson()`. Zuerst in der Sound-Basis (v7.40) |
| 1.8.5 | 1.2.3 | Lua-Ordner in Chunks (CRSF_ESP32 1.2.3): ein großer Ordner schrieb über das 64-Byte-Paket hinaus (Neustart-Schleife beim Laden des Lua). Zuerst in der Sound-Basis (v7.39) |
| 1.8.4 | 1.2.2 | S.Port Bus-Scan (Diagnose): jeder 3. Poll fragt reihum alle 28 Physical IDs ab, `sportScanJson()` listet antwortende IDs mit ihren Data-IDs und letztem Rohwert. Telemetrie unverändert. Zuerst in der Sound-Basis (v7.37) |
| 1.8.3 | 1.2.2 | Lecksensor misst wieder überall mit `analogReadMilliVolts()` (Code wie 1.8.1). Der Sonderweg aus 1.8.2 ist überflüssig, seit die Sound-Basis den neuen I2S-Treiber nutzt (v7.36) |
| 1.8.2 | 1.2.2 | Fix Bootschleife klassischer ESP32: Der Leckagesensor misst dort über den alten ADC-Treiber (`driver/adc.h` + `esp_adc_cal`) statt `analogReadMilliVolts()`. Sonst stehen neuer und alter ADC-Treiber (über den alten I2S-Treiber der Sound-Basis) zusammen in der Firmware und ESP-IDF bricht beim Start ab („ADC: CONFLICT!“). S3/C3 unverändert |
| 1.8.1 | 1.2.2 | Fix: Lua-Auswahlfelder über 256 Byte (LiPo Sensor 1/2, seit 1.6.0) überschrieben den Stack bei jedem Laden des Lua-Menüs. Puffer jetzt 512 Byte mit Längenprüfung, INFO-Felder auf 64 Byte begrenzt. Host-Test mit den echten LiPo-Optionen |
| 1.8.0 | 1.2.1 | Rolle „Leck“ (`UROLE_LECK` = 5) für Port/UART B/C: Leckagesensor `leak_sensor.*` (Fühler an RX, ohne VCC mit internem Pull-up oder TX als Versorgung, 1×/s getaktet, Spannungsschwelle auf ADC1-Pins, Alarm nach n s, CRSF-Temperatur-Frame Alarm/nass) mit gemeinsamem NVS (`lk*`), Lua (`leakLuaAdd`, 6 Felder), Web-JSON und JavaScript `rcLeak*`. Firmware-Update per WLAN: `rcOtaUpload` sperrt die Seite während des Uploads, meldet „Update erfolgreich“ und weist Komplett-Images ab (`RC_OTA_MAX`) |
| 1.7.0 | 1.2.1 | Werkseinstellung für alle Module (`factory_reset.*`): Rückhol-Kopie, Hardware-Schlüssel bleiben, Sounds nur auf Wunsch. BOOT-Taste zählt beim Loslassen (WLAN 2–5 s, Reset 10–15 s). `rcFactoryCard()` und Fehlertexte `no_undo`/`busy` in `/rc_common.js`. Host-Test `test_factory.cpp` |
| 1.5.3 | 1.2.1 | Nur Doku: `sport_lipo.h` nennt fuer die S.Port-Verdrahtung zusaetzlich zur Diode 1N4148 den notwendigen Widerstand 10 kΩ von der Signalleitung nach GND. Code unveraendert |
| 1.5.2 | 1.2.1 | CRSF_ESP32 1.2.1: WM-Kommandos unabhängig von der Zieladresse (Modul-Adresse ungleich 0 schaltete per Widget nicht mehr) |
| 1.5.1 | 1.2.0 | `funk_link`: Gesamtzähler in `/api/funk` (`total`: Frames raus/rein, gesendet, geschriebene Bytes, verworfen ohne Gegenstelle, Rückkanal aus, Rahmenfehler) für die Fehlersuche am Rückweg des Teilnehmers |
| 1.5.0 | 1.2.0 | Funk-Verbindung `funk_link.*` (ESP-NOW, aus der Funk-Brücke v0.1.9). CRSF_ESP32 1.2.0: Router-Port D für den Funk (`attach_funk_stream()`, `getDuplicatePorts()` Bit 2). Zuerst im RC-Multiswitch v5.01 und im CRSF-Router S3 v0.4.0, die anderen Kopien folgen |

Voraussetzung: ESP32 Arduino Core 3.x (Multiswitch: arduino-cli `esp32:esp32@3.0.7`, Soundmodule: PlatformIO pioarduino 51.03.07 = Core 3.0.7).
