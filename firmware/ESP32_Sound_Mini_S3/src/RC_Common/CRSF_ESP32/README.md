# CRSF_ESP32

Gemeinsame CRSF-Bibliothek für das ESP32-Soundmodul und den ESP32-Multiswitch (V2, V3, TXRX). Basis ist [CRSF_ESP32 von Ziege-One](https://github.com/Ziege-One/CRSF_ESP32) (GPL-3.0).

## Wo sie liegt

Seit 1.1.0 ist die Bibliothek Teil von **RC_Common** (gemeinsame Basis aller ESP32-Module, siehe `../README.md`). Jedes Projekt trägt eine identische Kopie des Ordners `RC_Common/`, darin `CRSF_ESP32/`. Eingebunden wird sie mit:

```cpp
#include "src/RC_Common/CRSF_ESP32/crsf_esp32.h"
```

**Regel:** Eine Änderung immer in allen Kopien nachziehen und `CRSF_ESP32_VERSION` in `crsf_esp32.h` hochzählen. Gleiche Versionsnummer heißt gleicher Inhalt. Die Host-Tests liegen in `RC_Common/tests/` (`sh RC_Common/tests/run_tests.sh`).

## Dateien

| Datei | Inhalt |
|---|---|
| `crsf_esp32.h/.cpp` | Klasse `CRSF`: Empfang, Parameter-Menü (Lua), Telemetrie, WM-Multiswitch-Kommandos |
| `crsf_esp32_protocol.h` | Frame-Typen, Adressen, Datentypen, Strukturen `LinkStatistics` und `DeviceInfo` |
| `crsf_platform.h` | `<Arduino.h>` auf dem ESP32, kleiner Ersatz auf dem Host für die Tests |

## Versionen

| Version | Änderung |
|---|---|
| 1.0.0 | Zusammengeführt aus Soundmodul v7.18 und Multiswitch v2.03/v3.12. Fixes laut CRSF-Spezifikation: Parser behält seinen Zustand über `read_packets()`-Aufrufe (halb empfangene Frames gingen verloren und zählten als CRC-Fehler); Link-Statistik 0x14 mit `uplinkRSSI2`, alle Felder korrekt zugeordnet; Command-CRC-Tabelle (0xBA) korrigiert; `send_command_MWPROP` mit Command-CRC; FOLDER-Eintrag ohne überzähliges Byte; ungenutztes `send_command()` entfernt. Neu: `getLinkStatistics()`, `getDeviceInfo()`, `attach_stream()`. |
| 1.1.0 | Router für die Modulkette (aus RC-Multiswitch v4.04): `init_router()` hängt bis zu zwei weitere UARTs (Port B/C) an. RC- und alle übrigen Frames von Port A gehen nach unten weiter, Extended-Frames an die eigene Adresse nicht; Antworten von unten gehen immer nach oben, nie von B nach C. Jeder Port hat eine Warteschlange (8 Frames), bei Überlauf fällt der älteste RC-Frame weg. Doppelte Moduladresse wird aus DEVICE_INFO von unten erkannt (`isDuplicateAddress()`). Neu: `getLastRcFrameMs()` für Failsafe und LED, `route_packets()`, Zähler `getFwdDown/Up/Dropped()`, FOLDER aus Array (`send_param_response_CRSF_FOLDER(id, parent, name, children, count)`). `init_crsf()` stellt die UART-Puffer vor `begin()` ein. |
| 1.1.1 | `getDuplicatePorts()`: an welchem Router-Port (Bit 0 = B, Bit 1 = C) die doppelte Adresse gemeldet wurde. Rein additiv, bisher nur im CRSF-Router ESP32-S3 (v0.3.6); bei der nächsten RC_Common-Runde in die übrigen Kopien übernehmen. |
| 1.2.0 | Port D für die Funk-Verbindung (RC_Common `funk_link.h`): `attach_funk_stream(Stream*)`. Frames von A gehen auch nach D, Antworten von D nach A, doppelte Adresse an D setzt Bit 2 in `getDuplicatePorts()`. Rein additiv. |
| 1.2.1 | CRSF-Kommandos (0x32, WM-Protokoll) werden wieder unabhängig von der Zieladresse angenommen, wie in der Ziege-One-Firmware. Das Widget schickt an eine feste Zieladresse, mit der Zielprüfung schaltete es nur bei Modul-Adresse 0. Gefiltert wird im Projekt nach WM-Code und Modul-Adresse. |
| 1.2.4 | Aufgeräumt (RC_Common 1.10.1): ungenutzte Funktionen entfernt, die keine Firmware aufruft (`send_rc_channels_packed`, `send_ping`, `set_crsf_channel`, `print_channels`, `send_command_MWSET4`/`MWSET4M`, `send_param`, `read_param`, `send_param_response_CRSF_FLOAT`/`STRING`, `send_tele_Attitude`, Getter `get_crfs_buffer`, `getDeviceInfo`, `getDeviceEntryReplyPending`, `getParamReadSource`) und auskommentierte Serial-Ausgaben gelöscht. `send_command_MWSET` meldet sich nur noch mit `DEBUG_CRSF_SEND`. Verhalten sonst unverändert |
| 1.2.3 | Lua-Ordner (FOLDER) werden wie Auswahlfelder in Chunks gesendet (`sendParamChunks()`). Ein Ordner mit langem Namen und vielen Kindern passte nicht in das 64-Byte-Paket und überschrieb den Stack: Sound-Basis „Einstellungen (ELRS CRSF)“ mit 29 Kindern → „Stack smashing protect failure“, Neustart-Schleife, Lua blieb bei 37 % hängen. |
| 1.2.2 | Lua-Auswahlfelder: Puffer 512 statt 256 Byte mit Längenprüfung. Die LiPo-Sensor-Felder (28 IDs, 320 Byte) schrieben über das Pufferende und zerstörten den Stack (z. B. falscher Text „ID 2 (A1)“ bei „WLAN jetzt“, WLAN ging nicht an). INFO-Felder werden auf den 64-Byte-Frame begrenzt. |
