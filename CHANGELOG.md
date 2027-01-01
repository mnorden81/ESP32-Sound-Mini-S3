# Versionsgeschichte Soundmodul Mini (S3 und C3)

Die Version wird bei jeder Änderung erhöht, weil sie als CRSF „Parameter Version Number“ an den Sender geht. Ab v0.09 gilt jede Version für S3 und C3. Neueste Version oben.

## v0.38 (RC_Common 1.15.2)
- **Fix: Lua-Menü über Funk lief mit der vorigen Version langsam (RC_Common 1.15.2).** Die neue Sendebremse ließ bei Stau auch Pakete mit Lua-Anfragen aus, der Sender musste dann nachfragen. Pakete mit Lua, Kommandos oder Telemetrie haben jetzt Vorrang (bis 16 statt 6 offene Pakete), nur reine Kanal-Frames werden bei Stau ausgelassen.
- **Funk sendet jetzt mit 6 Mbit/s statt 1 Mbit/s** (wie schon der WM-Modus). Eine Zentrale schickt jedes Paket einzeln an jeden Teilnehmer, bei 4 Teilnehmern 400 Pakete pro Sekunde. Mit 1 Mbit/s war die Luft so voll, dass am D1 Mini rund 40 % davon ausfielen (Verlust-Anzeige beim Teilnehmer). Alle Teile empfangen jede Rate, ältere Firmware bleibt kompatibel. Die Reichweite ist etwas geringer, im Modell spielt das keine Rolle.
- Noch nicht auf Hardware getestet.

## v0.37 (RC_Common 1.15.1)
- **Fix: Funk (ESP-NOW) brach nach 1–2 Minuten dauerhaft ab, alle Sensoren gingen verloren (RC_Common 1.15.1).** Aufgefallen am RC-Modellbauer-Soundmodul (D1 Mini) als Zentrale: Nach einem kurzen Stau im Funkteil startete die Selbstheilung ESP-NOW neu, danach war die Warteschlange sofort wieder voll, und das Modul startete den Funk bis zu 8-mal pro Sekunde neu. Es kam nichts mehr durch, die Teilnehmer gingen in den Failsafe und die WebUI war kaum noch erreichbar.
- Jetzt sind höchstens 6 Pakete gleichzeitig unterwegs. Ist das Funkteil voll, wird ein Paket ausgelassen (das nächste Kanal-Frame kommt wenige ms später), das gilt nicht mehr als Fehler. Neu gestartet wird nur noch, wenn 2 s lang gar keine Quittung kommt oder 50 echte Sendefehler hintereinander auftreten, und höchstens einmal je 10 s.
- Das serielle Protokoll nennt beim ersten Sendefehler und bei jedem Neustart den genauen Fehler, offene Pakete und freien Speicher; `/api/funk` hat dazu `lasterr` und `txbusy`.
- Gleicher Funk-Code in allen Modulen mit Funk, deshalb überall mit dieser Version.
- Noch nicht auf Hardware getestet.

## v0.36 (RC_Common 1.15.0)
- **Neustart neu: Taste und Lua-Feld.** Bisher ließ sich das Modul nur durch Strom aus neu starten, obwohl Port B/C und Funk „wirkt nach Neustart“ sagen. Jetzt gibt es die Taste „Modul neu starten“ (Reiter „Einstellung“, über der Werkseinstellung), Links „Jetzt neu starten“ bei Port B/C und Funk und das Lua-Feld „Neustart“ (Nein/Jetzt, ID 74, wie beim CRSF-Router). Vor dem Neustart speichert das Modul offene Einstellungen und blendet laufende Sounds weich aus (kein Knacken).
- **Firmware-Update speichert vorher.** Lua-Änderungen der letzten 0,5 s (nach einem Sound-Upload noch länger) gingen beim Neustart nach dem Update verloren. Jetzt speichert das Modul vor jedem Neustart (RC_Common 1.15.0).
- **WLAN bleibt nach einem Neustart an.** War das WLAN vor dem Neustart an (auch nur per BOOT-Taste, Lua oder Auto-WLAN), ist es danach sofort wieder an. Die Seite wartet, bis das Modul antwortet, und lädt dann neu. Nach Strom aus gilt wie bisher „Dauerhaft an“ bzw. die BOOT-Taste.
- Noch nicht auf Hardware getestet.

## v0.35 (RC_Common 1.14.1)
- **Schwelle bei „Modul S8050“ ausgeblendet (RC_Common 1.14.1).** Beim roten Modul wirkt die Schwelle nicht (nass ab 0,1 V fest). Die Zeile „Schwelle“ ist dann in der Weboberfläche und im Lua-Menü ausgeblendet, bei den anderen Versorgungen bleibt sie wie bisher.
- Noch nicht auf Hardware getestet.

## v0.34 (RC_Common 1.14.0)
- **Zwei Leckagesensoren getrennt (S3).** Die Rolle Leck geht jetzt an Port B und Port C gleichzeitig. Jeder Fühler hat eigene Einstellungen (Versorgung, Alarm nach, Schwelle, Telemetrie-ID) und meldet einen eigenen Alarm. Vorgabe Telemetrie-ID: Port B 5, Port C 6. Lua: Port B wie bisher Felder 62-67 („Leck B …“), Port C neu 68-73 („Leck C …“). WebUI: Blöcke „Leck Port B“ und „Leck Port C“. Der C3 hat keinen Port C, dort bleibt es bei einem Fühler an Port B.
- Update von einer Version mit einem Fühler: Die bisherigen Einstellungen bleiben bei dem Port, der Leck hatte. Der andere bekommt eine Kopie mit der nächsten Telemetrie-ID.
- **Neue Versorgung „Modul S8050“** für das rote Wassersensor-Modul (Anschlüsse S/+/−): S an RX, + an TX, − an GND. Trocken liegt S bei 0 V, nass ab 0,1 V meldet der Fühler Leck. Die Schwelle gilt in dieser Betriebsart nicht.
- Noch nicht auf Hardware getestet.

## v0.33 (RC_Common 1.12.2)
- **Funk ließ sich nach dem WM-Master nicht mehr sauber zurückstellen.** Die Bindephrase für den WM-Master galt nach dem Zurückstellen auch im eigenen Funk (Zentrale/Teilnehmer). Dann zählte statt der Kennung die UID aus der Phrase, und das Modul fand Zentrale oder CRSF-Link ohne Phrase nicht mehr. Jetzt sind beide Phrasen getrennt: Die Phrase im Modus WM-Master gilt nur dort, die optionale Phrase für Zentrale/Teilnehmer wird extra gespeichert. Das Feld „ELRS-Bindephrase“ und „Bindungs-UID“ im WebUI zeigen jeweils die Phrase der gewählten Betriebsart. Eine bisher gespeicherte Phrase bleibt die WM-Phrase; wer im eigenen Funk eine Phrase nutzte, trägt sie dort neu ein.
- **WM-Master: WLAN sprang mit der Kanalsuche mit.** Solange das Modul den WM-Master suchte, wechselte es alle 0,25 s den Funkkanal, und der WLAN-Zugang sprang mit (Handy/Laptop verloren die Verbindung, Einstellungen kamen nicht an). Jetzt sucht es nur bei ausgeschaltetem WLAN. Ist das WLAN an, bleibt es auf dem Startkanal, der dann zum Master passen muss (Vorgabe Kanal 1).
- **WM-Master ohne Bindephrase startet keinen Funk mehr.** Vorher liefen WLAN-Client und ESP-NOW trotzdem an (rund 47 KB Speicher) und CRSF über das Kabel war gesperrt. Jetzt nimmt das Modul CRSF über das Kabel, Lua und WebUI bleiben erreichbar (wie Sound-Basis v7.52).
- Noch nicht auf Hardware getestet.

## v0.32 (RC_Common 1.12.0)
- **Lua „Sound-Zuordnung“: Dateiliste wird gemerkt.** Bisher las das Modul für jedes Stück der Auswahlliste „Datei“ und beim Auswählen das Verzeichnis neu. Gilt für S3 und C3. Jetzt wird die Liste nur beim Öffnen des Menüs und beim Wechsel von „Platz“ gelesen, ein gescheitertes Lesen ersetzt die gemerkte Liste nie, und Anzeige und Schreiben rechnen mit derselben Liste. Weniger Speicherzugriffe, solange das Lua offen ist.
- Noch nicht auf Hardware getestet.

## v0.31 (RC_Common 1.12.0)
- **Eigener Funk optional mit Bindephrase (RC_Common 1.12.0):** Bei Zentrale und Teilnehmer kann jetzt statt der Fahrzeug-Kennung eine Bindephrase gelten (WebUI Funk, Feld „ELRS-Bindephrase“, „Löschen“ = wieder Kennung). Das Modul rechnet daraus die 6-Byte-UID (MD5 wie ELRS, dieselbe wie für den WM-Master) und sendet Paketkopf Version 2; es spricht dann nur mit Teilen mit derselben Phrase. Ohne Phrase bleibt alles wie bisher. Alle Teile eines Fahrzeugs gleich einstellen, auch den CRSF-Link (ab v0.6.0). Im Lua heißt die Kennung dann „Kennung (Phrase gilt)“. Host-Test `test_hdr_v2`.
- **WM-Master: auch Protokoll v6 (RC_Common 1.11.1):** Wilhelm Meier hat seinen ESP-NOW-Master am 25.12.2026 auf Protokoll v6 umgestellt (nicht kompatibel mit v5). Das Modul versteht jetzt v5 und v6 und antwortet in der Version des Masters, alte HR8E-Builds (v5) laufen weiter. Bei v6 hat der Master 3 Plätze für Module (0xD0 bis 0xD2), Platz 4 ist für seine PC-Bridge reserviert; Suchen „nur Steuer-Slaves“ und Abfragen an diesen Platz ignoriert das Modul. Host-Test `test_v6`, noch nicht mit einem v6-Master auf Hardware getestet.

## v0.30 (RC_Common 1.11.0)
- **Neu: Teilnehmer am ESP-NOW-Master von Wilhelm Meier (RC_Common 1.11.0, gleicher Stand wie RC-Multiswitch v5.19):** Funk-Betrieb 3 „Funk (WM-Master)“ (WebUI Einstellungen, Karte Funk; Lua: Funk, Betrieb). Ein ELRS-Empfänger mit Wilhelms ELRS-Fork (`-DWMESPNOW`, Protokoll v5) ist selbst der Master und schickt Kanäle, Lua und Schaltbefehle per ESP-NOW direkt an das Modul, ohne Kabel und ohne CRSF-Link. Bis zu 4 Module je Master.
  - Im WebUI die **ELRS-Bindephrase** wie beim Empfänger eintragen. Das Modul rechnet daraus die Bindungs-UID (MD5 wie ELRS) und speichert nur die UID.
  - Den WLAN-Kanal des Masters sucht das Modul selbst (Kanal 1 bis 13, Vorgabe beim Master Kanal 1). Solange jemand am WLAN des Moduls hängt, wird nicht gesucht.
  - Meldet der Master „ELRS-Link weg“ oder kommt 100 ms nichts, gibt das Modul keine Kanäle mehr aus (Failsafe). Funk sendet mit 6 Mbit/s wie Wilhelms Master.
  - Reiter Funk zeigt Master, Platz (Alias 0xD0 bis 0xD3), RSSI, ELRS-Link und UID. Lua „Verbindung“: „suche Master, K…“ bzw. „Platz 1 K1 ok“.
- Verlust beim WM-Master aus den Folgenummern der Abfragen gezählt (vorher 100 minus Abfragen pro Sekunde; Wilhelms Master fragt aber etwas seltener als 100-mal ab, die Anzeige war zu hoch). Hardware-Test: bei 20 cm Abstand stabil und ohne Verzögerung, bei 1,5 m nur −81 dBm (WLAN-Antenne des Empfängers).
- Unser eigener Funk (Zentrale/Teilnehmer) bleibt unverändert. **Pilot, noch nicht auf Hardware getestet.**

## v0.29 (RC_Common 1.10.2)
- **WLAN bleibt am Windows-Laptop verbunden (RC_Common 1.10.2):** Das Modul meldet sich beim Verbinden nicht mehr als Router (DHCP ohne Gateway und DNS). Vorher trug Windows 10/11 das Modul als Weg ins Internet ein und trennte nach einigen Minuten, erst Neuverbinden half.
- **Kein langer Hänger mehr, wenn ein Gerät aus dem WLAN fällt:** Die Hauptseite wird mit 3 s Zeitlimit gesendet (vorher bis zu 17 s Stillstand, `errno 11` im Log).
- Gleicher Fix wie Sound-Basis v7.46, dort auf Hardware getestet. In diesem Modul noch nicht auf Hardware getestet.

## v0.28 (RC_Common 1.10.1)
- **Aufgeräumt (RC_Common 1.10.1), keine neue Funktion:** In der CRSF-Bibliothek rund 300 Zeilen ungenutzter Code und auskommentierte Debug-Ausgaben entfernt. Die S.Port-Datei heißt jetzt `sport_bus` statt `sport_lipo`, weil sie seit 1.9.0 den ganzen Bus abfragt.
- Hilfetext zu „LiPo Quelle“: gilt für Pack 1, weitere Packs zählen hoch.
- Noch nicht auf Hardware getestet.

## v0.27 (RC_Common 1.10.0)
- **Funk schneller und robuster (RC_Common 1.10.0, Ideen aus Wilhelm Meiers ESP-NOW-Protokoll v5):**
  - **Bündel:** Mehrere CRSF-Frames (Kanäle, Telemetrie, Lua) fahren in einem Funkpaket. Ein Kanal-Frame schickt sofort, sonst nach spätestens 3 ms. Ältere Gegenstellen (vor RC_Common 1.10.0 bzw. CRSF-Link vor v0.5.0) bekommen weiter ein Paket je Frame, alles bleibt kompatibel.
  - **ELRS-Link-Status:** Als Zentrale wertet das Modul die Link-Statistik des Empfängers aus und schickt mit, ob der ELRS-Link steht. Als Teilnehmer gibt es bei „ELRS-Link weg“ keine Kanäle mehr aus und geht sofort in seinen Failsafe. Ohne Link-Statistik (kein ELRS) bleibt alles wie bisher.
  - **Selbstheilung:** 200 ms ohne Sende-Quittung oder 50 Sendefehler hintereinander = ESP-NOW-Neustart.
  - `/api/funk` zeigt `elrs` (0 unbekannt, 1 steht, 2 weg), `restarts`, Bündel raus/rein und je Gegenstelle `bundle`.
- Ohne Funk-Rolle ändert sich nichts. Noch nicht auf Hardware getestet.

## v0.26 (RC_Common 1.9.3)
- **S.Port wie bei FrSky (aus der Sound-Basis v7.40–v7.43):** Das Modul pollt jede ID, die am S.Port-Bus antwortet, nicht mehr nur die zwei LiPo-IDs. Mehrere Sensoren an einer Leitung funktionieren wie an einem FrSky-Empfänger.
- **Bis zu 6 LiPo-Sensoren:** „LiPo Sensor 1/2“ bleiben Pack 1/2, jeder weitere FLVSS mit eigener ID bekommt einen eigenen Pack mit eigener Zellen-Quelle (Basis + Pack-Nummer).
- **Weitere Sensoren:** S.Port-GPS (Position, Höhe, Geschwindigkeit, Kurs, Satelliten; Vorrang vor einem NMEA-GPS), Vario, FAS (Spannung, Strom, Tank), Drehzahl, Temperatur T1/T2 (Quelle 10), Fahrtmesser. Telemetrie reihum, höchstens 2 Frames je 100 ms.
- **Fix Lua-Menü (CRSF_ESP32 1.2.3):** Ordner werden in Chunks gesendet. Ein großer Ordner passte nicht ins 64-Byte-Paket und führte in der Sound-Basis zur Neustart-Schleife beim Laden des Lua.
- Weboberfläche: Reiter LiPo zeigt alle erkannten Packs mit ID, die Debug-Karte GPS zeigt auch ein S.Port-GPS, die S.Port-Diagnose zeigt „Telemetrie aus dem S.Port“ und den Bus-Scan.
- In der Sound-Basis auf Hardware getestet (2 FLVSS + GPS-Koordinator an einer Leitung). Im Sound Mini noch nicht auf Hardware getestet.

## v0.25
- **Alte Bedienung per Adresszeile entfernt.** Die Firmware nahm noch Befehle der früheren Original-Webseite an (`/next`, `/back`, `/Sound/on`, `?menu=`, `?VolumenSound=`, `?SoundON=`, `?WiFi_SSID=` usw.). Die heutige Weboberfläche benutzt keinen davon, sie arbeitet nur über `/api/*`. Über `?SoundON=`/`?SoundSPEED=` ließen sich außerdem ungeprüfte Quellwerte setzen. `/save` bleibt und antwortet jetzt mit `{"ok":true}` statt mit der ganzen Seite.
- Interne Namen ohne „SD“ (das Mini hat keine SD-Karte): `markFsActivity()`, `FS_SAVE_COOLDOWN_MS`, Log `[Upload]`. Unbenutzte Konstante `EIN_SEL_MAX` entfernt.
- Weboberfläche: OTA-Hinweis nennt die Arduino-IDE statt PlatformIO, S.Port-Diagnose verweist auf den Reiter LiPo statt auf „Seite 12“.
- Funktion, API und Lua-Menü sonst unverändert. Gilt für S3 und C3. Noch nicht auf Hardware getestet.

## v0.24
- **Soundausgabe auf den neuen I2S-Treiber umgestellt** (`driver/i2s_std.h` statt `driver/i2s.h`). Espressif hat den alten Treiber mit ESP-IDF 5.0 abgekündigt und entfernt ihn in ESP-IDF 6.0 ganz, der kommende Arduino-Core 4.0 könnte die Firmware sonst nicht mehr bauen. Einstellungen unverändert: Philips-I2S, 16 Bit Stereo, 44,1 kHz, DMA 8 × 256, Stille bei Leerlauf. Nur `XT_I2S_Audio` geändert; Mischer, Ausblenden, Schleifen und SD-Nachladen sind gleich geblieben.
- Kein MCLK-Ausgang mehr, auch nicht versehentlich auf GPIO0. MAX98357A und PCM5102A (SCK auf GND) brauchen keinen.
- Gilt für S3 und C3.
- Noch nicht auf Hardware getestet (Hörtest nötig).

## v0.23
- **Kein Knacken mehr beim Stoppen:** Ein Sound im Tippbetrieb (Taster losgelassen) und der Motor-Loop beim Abstellen werden jetzt in etwa 6 ms (256 Samples) ausgeblendet statt mitten in der Welle abgeschnitten. Neu `StopFade()` in `XT_I2S_Audio`; `Stop()` bleibt für Umbelegen/Neuladen hart. Idee aus Ziege-One ESP32-RC-Sound V0.42.
- **Nahtlose Schleife:** Am Dateiende einer Schleife (Loop-Sound, Motor-Loop, Wiederholungen) kam bisher ein Null-Sample in den Mix, und an der Schleifenstelle fehlten zwei Samples. Bei lauten Loops war das als leises Ticken bei jedem Durchlauf hörbar. Jetzt spult `NextSample()` sofort zurück und schließt das erste Sample direkt an das letzte an, auch bei 22,05 kHz und Motor-Drehzahl (Interpolation läuft durch). Idee aus Ziege-One V0.42.
- Das normale Ende einer Datei zählt nicht mehr als Nachlade-Unterlauf auf der Debug-Seite. Gilt für S3 und C3.
- Host-Test (Mischer mit Testdateien): Schleife ohne Sprung bei 44,1 und 22,05 kHz, Ausblenden 256 Samples, Wiederholungen zählen richtig. Gleich in allen Soundmodulen. Noch nicht auf Hardware getestet.

## v0.22 (RC_Common 1.8.1)
- **Fix Lua-Menü (RC_Common 1.8.1):** Die Auswahlfelder „LiPo Sensor 1/2“ (28 Physical IDs) ergeben eine 320 Byte lange Antwort, der Puffer in CRSF_ESP32 hatte nur 256 Byte. Bei jedem Laden des Lua-Menüs schrieb die Firmware über das Pufferende und zerstörte Speicher, auch wenn die Felder ausgeblendet waren (seit RC_Common 1.6.0). Folgen z. B. beim CRSF-Router: „WLAN jetzt“ zeigte „ID 2 (A1)“ statt Ein/Aus, WLAN ging nicht an. Puffer jetzt 512 Byte mit Längenprüfung, INFO-Felder auf 64 Byte begrenzt, Host-Test mit den echten LiPo-Optionen.
- Auf Hardware getestet (13.12.2026).

## v0.21 (RC_Common 1.8.0)
- **Neu: Port-Rolle „Leck“ (Leckagesensor)** an Port B oder Port C, gleich in allen Modulen (RC_Common `leak_sensor`). Fühler (z. B. Seeed Grove Water Sensor) an RX und GND, wahlweise TX als Versorgung. Einstellungen: Versorgung „Ohne VCC“ (interner Pull-up) oder „TX als VCC“ (empfindlicher), „Alarm nach“ 1–30 s, Schwelle 1,0–3,0 V oder Digital (nur an ADC-Pins, beim S3 Port B und C; beim C3 entscheidet der Pegel), Telemetrie-ID (Werkseinstellung 5) und ein 10-s-Test-Alarm. Telemetrie als CRSF-Temperatur: 100 = Alarm, 0 = trocken.
- Lua: Ordner „Einstellungen“, Felder 62–67, nur sichtbar, wenn ein Port die Rolle Leck hat. Web-UI: Zeilen unter Port B/C mit Live-Status (1 s). NVS `lkmode`, `lksec`, `lktid`, `lkthr`, auch im Export/Import. Rollenwechsel wirkt nach Neustart.
- **OTA-Update wie beim Multiswitch-Sound:** Während des Hochladens sperrt ein Fenster die Seite, danach „Update erfolgreich“ und Neuladen nach 15 s. Merged-.bin oder zu große Dateien werden vorher abgelehnt.
- Platz im Flash: Die Weboberfläche liegt jetzt gzip-gepackt im Programm (74 KB → 21 KB, `tools/webpage_gz.py`, Quelle `webpage.h`). Nötig, weil der C3 mit Leckagesensor sonst nicht mehr in den Flash passte. Belegung S3 87 %, C3 96 %.
- Gilt für S3 und C3. Auf Hardware getestet (13.12.2026).

## v0.20
- **Absturz-Schutz für die Sound-Ausgabe** (gleicher Fix wie Multiswitch-Sound v1.21, dort auf Hardware getestet: keine Neustarts und WLAN-Abbrüche mehr). Die drei Sound-Tasks (I2SConsumer, I2SProducer, SDReader) haben jetzt 8 KB statt 4 KB Stack. Beim Multiswitch-Sound lief der Stack des Mischers über, das Modul startete in einer Schleife neu (TG1WDT) und das WLAN brach ab.
- Der Mischpuffer (512 Byte) liegt jetzt fest im RAM statt auf dem Task-Stack.
- Fehlermeldungen „i2s_write failed“ und „FillBuffer: no free slot“ erscheinen nur noch einmal pro Fehlerserie (vorher eine Zeile je Block, Dauerlauf im Log); danach meldet das Modul, wann es wieder läuft.
- RAM: kostet 12 KB Heap (S3 und C3). Gilt für S3 und C3. Noch nicht auf Hardware getestet.

## v0.19 (RC_Common 1.7.0)
- **Neu: Werkseinstellung mit Rückhol-Kopie** (gleich in allen Modulen, RC_Common `factory_reset`). Löscht den NVS-Bereich `soundmini` komplett (Sound-Zuordnung, Lautstärke, Motor, Adresse, Gruppen, Port B/C, LiPo, WLAN, Gerätename, Funk, LED-Farbfolge) und startet neu. Bisher blieb das Modul nach „Werkseinstellung“ ohne Neustart stehen und speicherte die Werte erst später.
- Sound-Dateien im Flash und Flash-Backups bleiben; nur mit Haken „Auch alle Sound-Dateien löschen“ (Web) bzw. Lua „Sounds mitloeschen“ werden alle WAV-Dateien gelöscht.
- Vorher legt das Modul eine Rückhol-Kopie der Einstellungen an (zweiter NVS-Bereich). „Letzten Reset rückgängig“ / Lua „Reset rueckgaengig“ spielt sie zurück und startet neu.
- Auslöser: Web-Tab „Einstellungen“, Karte „Werkseinstellung“ (Bestätigung auf der Seite, ersetzt den alten Knopf im Tab Motor); Lua-Ordner „Werkseinstellung“ (Felder 58–61, „Sicher?“ und innerhalb von 10 s „JA, jetzt“); BOOT-Taste im Betrieb 10–15 s halten und loslassen (LED blinkt rot, ab 10 s Dauer-Rot, über 15 s = Abbruch).
- BOOT-Taste im Betrieb: WLAN jetzt mit 2–5 s halten und **loslassen** (vorher nach 2 s ohne Loslassen).
- Platz im Flash: Die Weboberfläche im Programm ist ohne Kommentare und Einrückungen gespeichert (rund 16 KB kleiner). Beim C3 mit esp32-Core 3.3.12 war das Programm sonst zu groß (vorher schon 99,8 % belegt).
- Gilt für S3 und C3. Noch nicht auf Hardware getestet.

## v0.18 (RC_Common 1.6.0)
- LiPo-Sensoren (FrSky FLVSS/MLVSS an einem Port mit Rolle S.Port) einstellbar: „LiPo Sensor 1“ und „LiPo Sensor 2“ wählen die Physical ID (ID 1–28, Werkseinstellung ID 2 = A1 und ID 3 = 22), „LiPo Quelle“ die Nummer der Zellspannungen im Sender (1+2 bis 15+16, Werkseinstellung 1+2). Haben mehrere Module LiPo-Sensoren, bekommt jedes Modul eine eigene Quelle, sonst überschreiben sich die Werte im Sender. Gleich in allen Modulen (RC_Common 1.6.0).
- Lua: Ordner „Einstellungen“, Felder 55–57, nur sichtbar, wenn Port B oder C S.Port ist. Web-UI Reiter „LiPo“: die IDs sind jetzt eine Auswahl statt Hex-Eingabe, dazu „LiPo Quelle“. Wirkt sofort. NVS `spsrc` neu, auch im Export/Import. Gilt für S3 und C3.
- Noch nicht auf Hardware getestet.

## v0.17
- **Neu: WAV-Prüfung beim Hochladen.** Die Weboberfläche liest den Dateianfang schon im Browser und lehnt Dateien ab, die das Modul nicht abspielen kann: MP3 mit .wav-Endung, keine WAV-Datei, komprimiert (z. B. ADPCM), 24/32 Bit, mehr als 2 Kanäle, über 48 kHz, zu groß für den freien Speicher. Die Meldung nennt den Grund und verweist auf den Sound-Aufbereiter. Hinweise (Datei wird trotzdem gespeichert) bei Stereo, über 22,05 kHz, 8 Bit oder abgeschnittener Datei. Das Modul prüft beim Empfang noch einmal (`wav_check.h`); eine vorhandene Datei gleichen Namens wird erst gelöscht, wenn der neue WAV-Kopf in Ordnung ist. Idee aus der Ziege-One-Firmware V0.42.
- **Neu: Löschschutz.** Im Tab „Speicher“ zeigt eine Datei, die noch auf einem Platz liegt, „Belegt“ statt „Löschen“. Ein Klick nennt die Plätze („Wird noch verwendet von: …“); gelöscht wird nur über „Plätze leeren und löschen“. Auch `/api/sounddelete` lehnt eine belegte Datei ohne `force=1` ab (Fehler `in_use`).
- Zeigt ein Platz auf eine fehlende Datei, steht oben unter „Zuordnung“ ein roter Hinweis, die Auswahl ist rot umrandet.
- Gleich in allen Soundmodulen. Gilt für S3 und C3. Keine neuen Lua-Felder.
- Noch nicht auf Hardware getestet.

## v0.16
- Fix: Lua-Ordner „Sound-Zuordnung“: Die Auswahl „Datei“ übernimmt die gewählte Datei jetzt sichtbar. Bisher stand die aktuelle Datei vorne in der Liste; nach der Auswahl hat das Modul neu sortiert, das ELRS-Lua behält aber seine alte Liste und zeigte darum wieder den alten Namen (die Zuordnung wirkte „nicht übernommen“, ein zweiter Versuch konnte eine falsche Datei treffen). Jetzt bleibt die Liste immer alphabetisch und jede Datei auf ihrer Position. Fehlt die aktuelle Datei oder passt sie nicht mehr in die Liste (max. 20 Dateien / 200 Zeichen), steht sie ganz hinten. Gleich in allen Soundmodulen. Gilt für S3 und C3.
- Noch nicht auf Hardware getestet.

## v0.14 (RC_Common 1.5.2)
- **Neu: Funk** (ESP-NOW, RC_Common `funk_link`), gleich wie Multiswitch v5.04: Betrieb Kabel / Kabel + Funk (Zentrale) / Funk (Teilnehmer). Als Teilnehmer kommt CRSF nur aus dem Funk, Port A bleibt frei, Port B/C geben weiter. Einstellungen im Lua-Ordner „Funk“ und in der Web-UI (Einstellung → Funk), gelten nach Neustart. NVS `fkmode fkid fkch fkpwr fkrate fkback`. Web-Tab „Funk“ mit Ampel, Zählern und Gegenstellen. WLAN läuft mit Funk auf dem Funkkanal. Gelber Doppelblitz bei zweiter Funk-Zentrale, blauer bei Adresskonflikt im Funk.
- **Lua-Menü neu:** statt je einem Ordner pro Sound ein Ordner „Sounds“ mit „Sound Nr“, „Name“ (zugeordnete Datei), Quelle, Kanal Nr, Volumen, Wiedergabe Mode, Test Sound. Gleich in allen Soundmodulen. Feld-IDs neu durchnummeriert (1–54), die Einstellungen bleiben erhalten.
- **S3: Port A und Port C getauscht.** Port A (Empfänger) liegt jetzt an den beschrifteten RX/TX-Pins (RX IO44, TX IO43, UART0), Port C an IO5/IO6 (UART2). Gleich wie Multiswitch S3 und CRSF-Router S3. **Kabel umstecken!** C3 unverändert (Port A war schon IO20/21).
- RC_Common 1.5.2: Multiswitch-Befehle (WM-Widget) wirken auch bei Modul-Adresse ungleich 0.
- Flash: S3 92,9 %, C3 96,8 % der App-Partition.
- Noch nicht auf Hardware getestet.

## v0.13 (RC_Common 1.4.0)
- Status-LED wie alle Module: grün langsam = OK, rot schnell = Failsafe / kein RC-Link, rot Aufblitzen = kein Signal (vorher aus), blau Doppelblitz = Adresskonflikt (neu), gelb Doppelblitz = doppelte Port-Rolle, violett = WLAN an.
- Neues Lua-Feld 62 „LED Farbfolge“ (RGB/GRB, NVS `ledrgb`). BOOT-Taste im Betrieb 2 s halten = WLAN an/aus.
- Noch nicht auf Hardware getestet.

## v0.12
- Sound-Zuordnung: Sounds behalten beim Hochladen ihren Namen (`sound_map.h`). Neuer Web-Tab „Speicher“ mit Auswahlliste je Platz, Lua-Ordner „Sound-Zuordnung“ (Felder 58–61).
- Vorhandene `loop.wav` … `sound4.wav` bleiben auf ihren Plätzen, die Zuordnung steht im Export/Backup.
- Noch nicht auf Hardware getestet.

## v0.11 (RC_Common 1.3.0)
- Fix: Port-Baudraten kommen im Lua vollständig an (Chunk-Fix).
- Ordner zeigen ihren Wert, z. B. „Motor (L 3)“. Felder ohne Wirkung werden ausgeblendet, Feldnummern unverändert.

## v0.10
- Lua: „Kanal Nr“ und „Kanal Nr Speed“ bleiben immer Zahlenfelder (bei Aus/Dauer gesperrt). Vorher ließ sich der Kanal nach Wechsel der Quelle erst nach Verlassen des Menüs ändern.

## v0.09
- Zweites Board **ESP32-C3 Pro Mini** im selben Code (`pins.h` wählt nach dem Board in der Arduino IDE). C3: Port A auf UART0 (IO20/21), Port B auf IO5/6, kein Port C, Audio-Tasks ohne festen CPU-Kern. CI baut S3 und C3.

## v0.08
- Belegung des Sound-Speichers wird aus den Dateien berechnet (4-KB-Blöcke) statt mit `LittleFS.usedBytes()`, das dauerhaft „100 %“ zeigte. Web und Lua zeigen denselben Wert.

## v0.07
- Web-Tab „Debug“: WAV-Liste zeigt, ob die Datei im Flash liegt. RAM-Zeile eindeutig, neue Karte „Dateien im Flash“.

## v0.06
- Speicherbelegung (Firmware, Sounds, RAM, PSRAM) im Web-Tab „Debug“ und im Lua-Ordner „Speicher“ (Felder 53–57). Auf Hardware getestet (28.10.2026).

## v0.05
- WLAN-Taste statt WLAN-Brücke: BOOT-Taste (GPIO0) innerhalb von 3 s nach dem Einschalten drücken = WLAN an. GPIO9 und der Jumper entfallen.

## v0.04 (RC_Common 1.2.0)
- Einstellungs-Backup im Flash statt auf SD-Karte, automatisch vor Import und Firmware-Update. Keine SD-Karte mehr, Sounds nur im Flash.

## v0.03 (RC_Common 1.1.0)
- Gemeinsame Basis RC_Common: Core 3.0.7, CRSF-Bibliothek mit Router (Modulkette über Port B/C), gemeinsame Rollennummern (Aus, CRSF, S.Port, GPS, Raw), gemeinsame NVS-Schlüssel, Lua-Menü als Tabelle, Status-LED, WLAN-Failsafe und OTA.
- Web-API: `portb_role`/`portc_role` statt `portb_mode`/`portc_mode` (alte Sicherungen werden umgerechnet).
- GPS-Baudrate „Auto“ (sucht die Rate, stellt das GPS auf 115200 Baud / 10 Hz).

## v0.02
- Port C ist ein Hardware-UART mit Rolle und Baudrate wie Port B, Pins verschoben.

## v0.01
- Erste Version, abgeleitet von ESP32-RC-Sound v7.19: nur CRSF, Motorsound + 4 Zusatzsounds.
