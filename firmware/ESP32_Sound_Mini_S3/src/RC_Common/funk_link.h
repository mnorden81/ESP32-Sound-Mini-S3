// funk_link.h - RC_Common: Module per Funk verbinden (ESP-NOW, seit 1.5.0)
//
// Aus der Funk-Bruecke v0.1.9 (CRSF-Router S3, pruefstand/Funk_Bruecke)
// uebernommen und als Datenstrom (Stream) verpackt, damit die CRSF-
// Bibliothek den Funk wie ein Kabel benutzt:
//
//   Zentrale    Modul am Empfaenger. CRSF kommt wie bisher am Kabel
//               (UART A) an und geht zusaetzlich in den Funk:
//               crsf.attach_funk_stream(&funk) (Port D des Routers).
//   Teilnehmer  Modul ohne Kabel zum Empfaenger. CRSF kommt aus dem Funk:
//               crsf.attach_stream(&funk) statt init_crsf().
//
// Alle Teile mit derselben Fahrzeug-Kennung und demselben Funkkanal bilden
// ein Netz. Seit 1.12.0 optional statt der Kennung die UID aus einer
// Bindephrase (seit 1.12.2 cfg.ownUidSet, getrennt von der WM-Phrase cfg.uidSet; Paketkopf Version 2, siehe funk_bundle.h). Daten gehen direkt (Unicast mit Quittung und Wiederholung durch
// den Funkchip) an jede bekannte Gegenstelle, ein Rundruf-Ping alle 200 ms
// meldet Name, Rolle und CRSF-Adresse. Eine Zentrale spricht nur mit
// Teilnehmern und Bruecken, ein Teilnehmer nur mit Zentrale und Bruecken.
// Das Paketformat ist dasselbe wie bei der Funk-Bruecke (Version 1), eine
// Bruecke kann also auf einer der beiden Seiten stehen.
//
// Seit 1.10.0 (Ideen aus Wilhelm Meiers ESP-NOW-Protokoll v5):
//   - Buendel: Gegenstellen, die es im Ping melden (FUNK_CAP_BUNDLE),
//     bekommen mehrere CRSF-Frames in einem Funkpaket (PKT_BUNDLE). Ein
//     Kanal-Frame schickt das Buendel sofort los, sonst spaetestens nach
//     FUNK_BUNDLE_WAIT_MS. Aeltere Gegenstellen bekommen weiter ein Paket
//     je Frame (PKT_DATA).
//   - ELRS-Link-Status: Die Zentrale merkt sich die Link-Statistik (0x14)
//     vom Empfaenger und schickt in jedem Buendel mit, ob der ELRS-Link
//     steht. Meldet sie "Link weg", gibt ein Teilnehmer keine Kanal-Frames
//     mehr aus, das Modul geht sofort in seinen Failsafe.
//   - Selbstheilung: Bleibt die Sende-Quittung des Funkchips aus oder
//     schlaegt das Senden dauernd fehl, startet ESP-NOW neu.
//
// Seit 1.11.0 (Rolle FUNK_WM, funk_wm.h): Teilnehmer am ESP-NOW-Master
// von Wilhelm Meier (ELRS-Fork, Protokoll v5). Der ELRS-Empfaenger selbst
// ist der Master, fragt das Modul alle 10 ms ab und schickt Kanaele und
// Lua/Kommandos mit. Statt Kennung gilt die ELRS-Bindephrase (UID), der
// Kanal wird gesucht (Start mit cfg.ch, Wilhelms Vorgabe ist Kanal 1).
// Abfrage und Antwort laufen in einer eigenen Task mit Zeitgeber, weil
// die Antwort 200 bis 800 us nach der Abfrage gesendet sein muss.
//
// Failsafe: kommt nichts mehr aus dem Funk, liefert der Teilnehmer keine
// CRSF-Frames mehr. Das Modul geht dann in seinen eigenen Failsafe wie bei
// abgezogenem Kabel.
//
// WLAN: Funk und Access Point teilen sich das Funkteil und muessen auf
// demselben Kanal laufen. Das Projekt startet den AP mit
// WiFi.softAP(ssid, pass, funk.channel()) und ruft danach (auch nach dem
// Abschalten) funk.wifiChanged() auf. WiFi.mode() muss WIFI_AP_STA sein,
// solange der Funk aktiv ist.
//
// Nur ESP32 (Arduino Core 3.x).
#ifndef RC_FUNK_LINK_H
#define RC_FUNK_LINK_H

#include <stdint.h>

// Rolle (Konstanten statt enum, siehe Hinweis in uart_roles.h)
static constexpr uint8_t FUNK_AUS        = 0;
static constexpr uint8_t FUNK_ZENTRALE   = 1;
static constexpr uint8_t FUNK_TEILNEHMER = 2;
static constexpr uint8_t FUNK_BRUECKE    = 3;   // nur als Gegenstelle
static constexpr uint8_t FUNK_WM         = 4;   // 1.11.0: Teilnehmer an Wilhelms Master

struct FunkConfig {
    uint8_t id     = 1;     // Fahrzeug-Kennung 1..255
    uint8_t ch     = 1;     // Funkkanal 1..13
    uint8_t pwr    = 20;    // Sendeleistung dBm (2..20)
    uint8_t rateMs = 10;    // Zentrale: Kanal-Frames hoechstens alle n ms (0 = alle)
    bool    back   = true;  // Teilnehmer: Rueckkanal (Lua, Telemetrie)
    uint8_t uid[6] = {0};   // 1.11.0 FUNK_WM: ELRS-Bindungs-UID aus der Bindephrase
    bool    uidSet = false;
    uint8_t ownUid[6] = {0};   // 1.12.2: eigene, optionale Bindephrase fuer Zentrale/Teilnehmer
    bool    ownUidSet = false; // (gesetzt gilt sie statt der Kennung); getrennt von der WM-Phrase
};

// 1.12.2: Bindephrase je Betriebsart - wm = WM-Master (uid), sonst eigener Funk (ownUid)
inline void funkSetPhraseUid(FunkConfig& c, bool wm, const uint8_t* u) {
    uint8_t* d = wm ? c.uid : c.ownUid;
    for (int i = 0; i < 6; i++) d[i] = u ? u[i] : 0;
    (wm ? c.uidSet : c.ownUidSet) = (u != nullptr);
}
inline bool funkPhraseSet(const FunkConfig& c, bool wm) { return wm ? c.uidSet : c.ownUidSet; }

// Auswahllisten fuer Lua/WebUI
static constexpr uint8_t FUNK_PWR_COUNT  = 6;
static constexpr uint8_t FUNK_RATE_COUNT = 5;
extern const uint8_t FUNK_PWR_VALUES[FUNK_PWR_COUNT];    // 2 5 8 11 15 20
extern const uint8_t FUNK_RATE_VALUES[FUNK_RATE_COUNT];  // 0 5 10 20 50
#define FUNK_PWR_OPTIONS  "2 dBm;5 dBm;8 dBm;11 dBm;15 dBm;20 dBm"
#define FUNK_RATE_OPTIONS "jedes Frame;5 ms;10 ms;20 ms;50 ms"
uint8_t funkPwrIndex(uint8_t dbm);
uint8_t funkRateIndex(uint8_t ms);
void    funkConfigClamp(FunkConfig& c);
const char* funkRoleName(uint8_t role);

#include "funk_bundle.h"   // 1.10.0: Buendel und ELRS-Link-Status
#include "funk_wm.h"       // 1.11.0: Wilhelms ESP-NOW-Master (v5, 1.11.1: v6)

// UID als Text "8f:34:b8:30:45:7a" (out mind. 18 Byte), "" ohne UID.
// 1.12.2: wm = false liefert die UID des eigenen Funks
void funkUidText(const FunkConfig& c, char* out, bool wm = true);

#if defined(ARDUINO) && defined(ESP32)
#include <Arduino.h>
#include <Preferences.h>
#include <WebServer.h>

#define FUNK_MAX_PEERS  8
#define FUNK_RING       1024   // Empfangspuffer (Bytes) fuer die CRSF-Seite

// NVS-Schluessel fkid fkch fkpwr fkrate fkback (1.11.0: fkuid) im Namensraum des Projekts
void funkConfigLoad(Preferences& p, FunkConfig& c);
void funkConfigSave(Preferences& p, const FunkConfig& c);

struct FunkWmRx;   // 1.11.0, in funk_link.cpp

class FunkLink : public Stream {
public:
    // Funk starten. role FUNK_AUS = nichts tun. name = Name in der
    // Gegenstellen-Liste (max. 16 Zeichen), crsfAddr = eigene CRSF-Adresse.
    bool begin(uint8_t role, const FunkConfig& cfg, const char* name, uint8_t crsfAddr);
    // Jeden Loop VOR crsf.read_packets() aufrufen: Empfang, Ping, Statistik
    void loop();
    // Nach WiFi.softAP()/softAPdisconnect(): Kanal und Sendeleistung neu setzen
    void wifiChanged();

    void setName(const char* name);
    void setCrsfAddr(uint8_t a) { crsfAddr_ = a; }

    bool    active()   const { return role_ != FUNK_AUS; }
    uint8_t role()     const { return role_; }
    uint8_t channel()  const { return role_ == FUNK_WM ? wmCh_ : cfg_.ch; }
    const FunkConfig& config() const { return cfg_; }
    bool connected() const;      // Gegenstelle in den letzten 500 ms gehoert
    bool conflict()  const;      // Zentrale hoert eine zweite Zentrale
    bool dupAddr()   const;      // Gegenstelle mit derselben CRSF-Adresse
    // 1.10.0: ELRS-Link laut Zentrale (Teilnehmer) bzw. am Kabel (Zentrale):
    // 0 = unbekannt, 1 = steht, 2 = weg
    uint8_t elrsLink() const;
    uint32_t restarts() const { return restarts_; }
    uint8_t partnerCount() const;
    float   worstLoss() const;   // Verlust in %, schlechteste Gegenstelle
    int8_t  worstRssi() const;

    String summaryJson() const;  // fuer /api/status ("null" ohne Funk)
    String statusJson()  const;  // fuer /api/funk
    void   resetStats();
    // GET /api/funk, POST /api/funk/reset
    void   registerWeb(WebServer& server);

    // Stream (CRSF-Seite)
    int    available() override;
    int    read() override;
    int    peek() override;
    size_t write(uint8_t b) override;
    size_t write(const uint8_t* buf, size_t len) override;
    int    availableForWrite() override { return 512; }
    void   flush() override {}

    struct Peer {
        bool     used;
        bool     pinged;        // Ping empfangen (Name/Rolle bekannt)
        bool     espAdded;
        uint8_t  mac[6];
        char     name[17];
        uint8_t  role;          // FUNK_* (alte Bruecke = FUNK_BRUECKE)
        uint8_t  crsfAddr;      // 0 = unbekannt
        int8_t   rssi;
        bool     haveSeq;
        uint16_t lastSeq;
        uint32_t lastMs, lastAnyMs, sinceMs;
        uint32_t rx, lost, rxSec, rxSecLast, dropouts, maxGapMs;
        uint8_t  caps;          // 1.10.0: FUNK_CAP_* aus dem Ping
        bool     haveSeqB;      // eigene Paketnummer fuer Buendel
        uint16_t lastSeqB;
        uint8_t  elrsFlags;     // letzte Buendel-Flags der Gegenstelle
        uint32_t elrsMs;
    };

    // intern (Callback aus dem WLAN-Task)
    void onRecvRaw(const uint8_t* mac, const uint8_t* data, int len, int8_t rssi);
    void onSentRaw(bool ok, bool unicast);
    void wmWorker();   // 1.11.0: Task fuer Abfrage/Antwort

    // 1.11.0 FUNK_WM: Zustand fuer Lua/Web
    uint8_t wmSlot() const { return wm_.slot; }
    bool    wmMasterFound() const;
    bool    wmChannelsValid() const { return wm_.valid; }

private:
    struct Counters { uint32_t framesOut, framesIn, rcOut, rcIn, sent; };
    void handle(const uint8_t* mac, const uint8_t* data, int len, int8_t rssi);
    void sendPing();
    void sendFrame(const uint8_t* f, uint8_t n);
    void flushBundle();
    bool seqStep(Peer& p, uint16_t seq, bool bundle, uint32_t now);
    void deliver(const uint8_t* f, uint8_t n, bool dropRc);
    bool espSend(const uint8_t* mac, const uint8_t* data, size_t len, bool prio = false);
    void radioStart();
    void radioRestart(const char* why);
    bool isPartner(const Peer& p) const;
    // 1.12.0: eigene UID aus der Bindephrase, nullptr = Kennung gilt
    const uint8_t* myUid() const { return cfg_.ownUidSet ? cfg_.ownUid : nullptr; }   // 1.12.2: eigene Phrase
    bool reachable(const Peer& p, uint32_t now) const;
    Peer* findPeer(const uint8_t* mac, bool create);
    void peerRegister(Peer& p);
    void everySecond();
    void ringPut(const uint8_t* f, uint8_t n);

    uint8_t    role_ = FUNK_AUS;
    FunkConfig cfg_;
    char       name_[17] = {0};
    uint8_t    crsfAddr_ = 0;
    uint8_t    myMac_[6] = {0};
    void*      rxQueue_ = nullptr;
    Peer       peers_[FUNK_MAX_PEERS] = {};
    uint16_t   txSeq_ = 0;
    uint32_t   lastPingMs_ = 0, lastSecMs_ = 0, lastRcSentMs_ = 0, startMs_ = 0;
    uint32_t   lastPartnerMs_ = 0;
    Counters   cnt_ = {}, cntSec_ = {}, cntLast_ = {};
    volatile uint32_t noAck_ = 0, qFull_ = 0;
    uint32_t   sendErr_ = 0, crcErr_ = 0, stale_ = 0, rateDrop_ = 0;
    // 1.5.1: Gesamtzaehler fuer die Fehlersuche (Rueckweg Teilnehmer)
    uint32_t   wrBytes_ = 0, wrResync_ = 0, backDrop_ = 0, noPeer_ = 0;
    // CRSF-Seite: Empfangsring und Sende-Zusammenbau
    uint8_t    ring_[FUNK_RING];
    uint16_t   rHead_ = 0, rCount_ = 0;
    uint8_t    tx_[64];
    uint8_t    txPos_ = 0;
    // 1.10.0: Buendel, ELRS-Status, Selbstheilung
    FunkBundle    bundle_;
    FunkElrsState elrs_;
    uint16_t   txSeqB_ = 0;
    uint32_t   bundlesOut_ = 0, bundlesIn_ = 0, elrsDrop_ = 0;
    volatile uint32_t cbCount_ = 0, lastCbMs_ = 0;
    uint32_t   submitCount_ = 0, waitSinceMs_ = 0, restarts_ = 0;
    uint16_t   errRun_ = 0;
    uint32_t   txBusy_ = 0, lastRestartMs_ = 0;   // 1.15.1: Sendebremse, Neustart-Sperre
    int32_t    lastErr_ = 0;                      // 1.15.1: letzter esp_now_send-Fehler
    // 1.11.0 FUNK_WM (Wilhelms Master), Felder ab hier nur in dieser Rolle
    bool       wmBegin();
    void       wmLoop();
    void       wmHandle(const FunkWmRx& it);
    void       wmTransmit(uint32_t now);
    void       wmRadioRestart();
    void       wmMasterPeer(const uint8_t* mac);
    void       wmClear();
    String     wmStatusJson() const;
    WmSlave    wm_;
    void*      wmTask_ = nullptr;
    void*      wmTimer_ = nullptr;
    void*      wmPktQ_ = nullptr;    // Funkpakete WLAN-Task -> Worker
    void*      wmInQ_ = nullptr;     // Frames Worker -> loop()
    void*      wmOutQ_ = nullptr;    // Frames loop() -> Worker
    volatile uint8_t  wmCh_ = 1;
    volatile bool     wmScanOk_ = true;      // Kanalsuche erlaubt (kein WLAN-Gast)
    volatile bool     wmSentFlag_ = false, wmSentOk_ = false;
    bool       wmSubmitted_ = false, wmPaySent_ = false;
    uint32_t   wmSubmitAt_ = 0, wmScanAt_ = 0;
    uint8_t    wmPay_[WM_MAX_PAYLOAD];
    uint8_t    wmPayLen_ = 0;
    uint8_t    wmPeer_[6] = {0};
    volatile int8_t   wmRssi_ = 0;
    volatile uint32_t wmReplies_ = 0, wmFail_ = 0, wmMissed_ = 0, wmBad_ = 0, wmInFull_ = 0;
    volatile uint32_t wmSinceMs_ = 0, wmLastMs_ = 0, wmDrops_ = 0, wmMaxGapMs_ = 0;
    uint32_t   wmPollMark_ = 0, wmMissMark_ = 0;   // 1.11.0: Verlust aus Folgenummern
    float      wmLossLast_ = 0;
    uint32_t   wmCycSec_ = 0, wmCycLast_ = 0, wmRepSec_ = 0, wmRepLast_ = 0, wmScanAllowMs_ = 0;
};
#endif

#endif
