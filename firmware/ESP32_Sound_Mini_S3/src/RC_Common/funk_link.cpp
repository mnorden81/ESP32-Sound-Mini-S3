// funk_link.cpp - RC_Common, siehe funk_link.h
#include "funk_link.h"
#include <string.h>

const uint8_t FUNK_PWR_VALUES[FUNK_PWR_COUNT]   = {2, 5, 8, 11, 15, 20};
const uint8_t FUNK_RATE_VALUES[FUNK_RATE_COUNT] = {0, 5, 10, 20, 50};

uint8_t funkPwrIndex(uint8_t dbm) {
    for (uint8_t i = 0; i < FUNK_PWR_COUNT; i++) if (FUNK_PWR_VALUES[i] >= dbm) return i;
    return FUNK_PWR_COUNT - 1;
}
uint8_t funkRateIndex(uint8_t ms) {
    for (uint8_t i = 0; i < FUNK_RATE_COUNT; i++) if (FUNK_RATE_VALUES[i] >= ms) return i;
    return FUNK_RATE_COUNT - 1;
}
void funkConfigClamp(FunkConfig& c) {
    if (c.id == 0) c.id = 1;
    if (c.ch < 1 || c.ch > 13) c.ch = 1;
    c.pwr    = FUNK_PWR_VALUES[funkPwrIndex(c.pwr)];
    c.rateMs = FUNK_RATE_VALUES[funkRateIndex(c.rateMs)];
}
const char* funkRoleName(uint8_t role) {
    switch (role) {
        case FUNK_ZENTRALE:   return "Zentrale";
        case FUNK_TEILNEHMER: return "Teilnehmer";
        case FUNK_BRUECKE:    return "Brücke";
        case FUNK_WM:         return "WM-Teilnehmer";
        default:              return "Aus";
    }
}

void funkUidText(const FunkConfig& c, char* out, bool wm) {
    if (!funkPhraseSet(c, wm)) { out[0] = 0; return; }
    const uint8_t* uid = wm ? c.uid : c.ownUid;
    static const char hx[] = "0123456789abcdef";
    for (int i = 0; i < 6; i++) {
        out[3 * i] = hx[uid[i] >> 4];
        out[3 * i + 1] = hx[uid[i] & 15];
        out[3 * i + 2] = i < 5 ? ':' : 0;
    }
}

#if defined(ARDUINO) && defined(ESP32)
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_mac.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <esp_timer.h>
#include <esp_random.h>

void funkConfigLoad(Preferences& p, FunkConfig& c) {
    FunkConfig d;
    c.id     = p.getUChar("fkid",   d.id);
    c.ch     = p.getUChar("fkch",   d.ch);
    c.pwr    = p.getUChar("fkpwr",  d.pwr);
    c.rateMs = p.getUChar("fkrate", d.rateMs);
    c.back   = p.getBool ("fkback", d.back);
    c.uidSet = p.getBytes("fkuid", c.uid, 6) == 6;   // 1.11.0
    if (!c.uidSet) memset(c.uid, 0, 6);
    c.ownUidSet = p.getBytes("fkouid", c.ownUid, 6) == 6;   // 1.12.2: eigener Funk
    if (!c.ownUidSet) memset(c.ownUid, 0, 6);
    funkConfigClamp(c);
}
void funkConfigSave(Preferences& p, const FunkConfig& c) {
    p.putUChar("fkid",   c.id);
    p.putUChar("fkch",   c.ch);
    p.putUChar("fkpwr",  c.pwr);
    p.putUChar("fkrate", c.rateMs);
    p.putBool ("fkback", c.back);
    if (c.uidSet) p.putBytes("fkuid", c.uid, 6);       // 1.11.0
    else if (p.isKey("fkuid")) p.remove("fkuid");
    if (c.ownUidSet) p.putBytes("fkouid", c.ownUid, 6);  // 1.12.2
    else if (p.isKey("fkouid")) p.remove("fkouid");
}

// ── Paketformat (gleich wie Funk-Bruecke v0.1.9, Version 1; seit 1.12.0
//    Version 2 mit Bindephrase-UID, siehe funkWriteHdr() in funk_bundle.h) ─
enum : uint8_t { PKT_DATA = 1, PKT_PING = 2, PKT_PONG = 3, PKT_BUNDLE = 4 };   // 4 seit 1.10.0
struct __attribute__((packed)) PktHdr {
    uint8_t  magic0, magic1;   // 'P','F'
    uint8_t  version;          // 1
    uint8_t  group;            // Fahrzeug-Kennung
    uint8_t  type;             // PKT_*
    uint16_t seq;              // fortlaufend je Sender (nur DATA)
};
// Bruecke v0.1.9 sendet tUs + name (20 Byte) und liest nur diese; Rolle
// und CRSF-Adresse haengen hinten dran (RC_Common 1.5.0), caps seit 1.10.0.
// Aeltere Gegenstellen lesen nur ihren Teil und ignorieren den Rest.
struct __attribute__((packed)) PingBody { uint32_t tUs; char name[16]; uint8_t role; uint8_t crsfAddr; uint8_t caps; };
static constexpr int PING_OLD_LEN = 22;   // PingBody ohne caps (1.5.0 bis 1.9.x)
struct __attribute__((packed)) PongBody { uint8_t to[6]; uint32_t tUs; };

static const uint8_t BCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static constexpr uint32_t PING_MS      = 200;
static constexpr uint32_t GAP_MS       = 200;    // Aussetzer
static constexpr uint32_t ALIVE_MS     = 500;    // "verbunden"
static constexpr uint32_t REACH_MS     = 1000;   // noch Daten hinschicken
static constexpr int      RXQ_LEN      = 16;
static constexpr int      RXQ_DATA     = FUNK_HDR_MAX + FUNK_BUNDLE_MAX;   // Kopf + Buendel
// 1.15.1: Selbstheilung nur noch bei echtem Haenger. Vorher startete schon
// ein kurzer Stau (200 ms ohne Quittung bzw. 50x ESP_ERR_ESPNOW_NO_MEM)
// ESP-NOW neu, danach war die Warteschlange sofort wieder voll und das
// Modul startete bis zu 8-mal pro Sekunde neu (D1 Mini als Zentrale).
static constexpr uint32_t ACK_WAIT_MS  = 2000;   // Selbstheilung: so lange gar keine Quittung
static constexpr uint16_t ERR_RUN_MAX  = 50;     //   bzw. so oft hintereinander echte Sendefehler
static constexpr uint32_t RESTART_GAP_MS = 10000;   // hoechstens ein Neustart je 10 s
static constexpr int32_t  TX_OPEN_MAX  = 6;      // 1.15.1: so viele Pakete gleichzeitig unterwegs
static constexpr int32_t  TX_OPEN_PRIO = 16;     // 1.15.2: Lua/Telemetrie/Kommandos duerfen mehr

struct FunkRxItem { uint8_t mac[6]; int8_t rssi; uint8_t len; uint8_t data[RXQ_DATA]; };

static FunkLink* s_funk = nullptr;

static uint8_t crc8d5(const uint8_t* p, uint8_t n) {
    uint8_t c = 0;
    while (n--) {
        c ^= *p++;
        for (int i = 0; i < 8; i++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0xD5) : (uint8_t)(c << 1);
    }
    return c;
}

static void onRecvCb(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
    if (!s_funk || !info) return;
    s_funk->onRecvRaw(info->src_addr, data, len, info->rx_ctrl ? (int8_t)info->rx_ctrl->rssi : 0);
}
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 5, 0)
static void onSentCb(const esp_now_send_info_t* info, esp_now_send_status_t st) {
    const uint8_t* mac = info ? info->des_addr : nullptr;
#else
static void onSentCb(const uint8_t* mac, esp_now_send_status_t st) {
#endif
    if (!s_funk) return;
    s_funk->onSentRaw(st == ESP_NOW_SEND_SUCCESS, mac && memcmp(mac, BCAST, 6) != 0);
}

// 1.11.0 FUNK_WM: Paket mit Empfangszeit fuer den Worker
struct FunkWmRx { uint8_t mac[6]; int8_t rssi; uint8_t len; uint32_t t; uint8_t data[WM_MAX_PACKET]; };
struct FunkWmFrame { uint8_t len; uint8_t data[64]; };

// WLAN-Task: nur pruefen und in die Warteschlange, Auswertung in loop()
void FunkLink::onRecvRaw(const uint8_t* mac, const uint8_t* data, int len, int8_t rssi) {
    if (role_ == FUNK_WM) {
        if (!wmPktQ_ || len < (int)WM_HEADER || len > (int)WM_MAX_PACKET || data[0] != 'E' || data[1] != 'N') return;
        FunkWmRx it;
        it.t = (uint32_t)esp_timer_get_time();
        memcpy(it.mac, mac, 6);
        it.rssi = rssi;
        it.len = (uint8_t)len;
        memcpy(it.data, data, len);
        if (xQueueSend((QueueHandle_t)wmPktQ_, &it, 0) != pdTRUE) qFull_++;
        xTaskNotifyGive((TaskHandle_t)wmTask_);
        return;
    }
    if (len < (int)sizeof(PktHdr) || len > RXQ_DATA) return;
    if (!funkCheckHdr(data, len, cfg_.id, myUid())) return;   // 1.12.0: Kennung oder Bindephrase
    FunkRxItem it;
    memcpy(it.mac, mac, 6);
    it.rssi = rssi;
    it.len  = (uint8_t)len;
    memcpy(it.data, data, len);
    if (xQueueSend((QueueHandle_t)rxQueue_, &it, 0) != pdTRUE) qFull_++;
}

void FunkLink::onSentRaw(bool ok, bool unicast) {
    if (role_ == FUNK_WM) {
        wmSentOk_ = ok;
        wmSentFlag_ = true;
        if (wmTask_) xTaskNotifyGive((TaskHandle_t)wmTask_);
        return;
    }
    cbCount_++;
    lastCbMs_ = millis();
    if (!ok && unicast) noAck_++;
}

// Jedes Senden laeuft hier durch: zaehlt fuer die Selbstheilung mit.
// 1.15.1: Sendebremse. Sind schon TX_OPEN_MAX Pakete ohne Quittung
// unterwegs, wird das Paket ausgelassen (txBusy_, kein Fehler): Kanal-
// Frames kommen ohnehin alle paar ms neu. 1.15.2: Pakete mit anderen
// Frames (prio: Lua-Anfragen, Kommandos, Telemetrie) duerfen bis
// TX_OPEN_PRIO offen sein, sonst lief das Lua-Menue ueber Funk langsam. ESP_ERR_ESPNOW_NO_MEM (Warte-
// schlange des Funkteils voll) zaehlt ebenfalls nur als Stau.
bool FunkLink::espSend(const uint8_t* mac, const uint8_t* data, size_t len, bool prio) {
    uint32_t cb = cbCount_;
    int32_t open = (int32_t)(submitCount_ - cb);
    if (open < 0) { submitCount_ = cb; open = 0; }   // spaete Quittungen nach Neustart
    if (open >= (prio ? TX_OPEN_PRIO : TX_OPEN_MAX)) { txBusy_++; return false; }
    esp_err_t e = esp_now_send(mac, data, len);
    if (e == ESP_OK) {
        if (open == 0) waitSinceMs_ = millis();   // erste offene Quittung
        submitCount_++;
        errRun_ = 0;
        return true;
    }
    lastErr_ = (int32_t)e;
    if (e == ESP_ERR_ESPNOW_NO_MEM) { txBusy_++; return false; }
    sendErr_++;
    if (errRun_ == 0) Serial.printf("Funk: Sendefehler %s (0x%X)\n", esp_err_to_name(e), (unsigned)e);
    if (errRun_ < 0xFFFF) errRun_++;
    return false;
}

// ESP-NOW starten bzw. nach einem Neustart wieder einrichten
void FunkLink::radioStart() {
    if (role_ == FUNK_WM) {   // 1.11.0: Kanal 0 = "der gerade eingestellte" (Kanalsuche)
        esp_wifi_set_channel(wmCh_, WIFI_SECOND_CHAN_NONE);
        esp_wifi_set_max_tx_power(cfg_.pwr * 4);
        esp_now_register_recv_cb(onRecvCb);
        esp_now_register_send_cb(onSentCb);
        // 6 Mbit/s wie Wilhelms Master und Slaves: Die Anmeldung muss
        // spaetestens 1,6 ms nach der Suche beim Master sein. Mit der
        // Standardrate 1 Mbit/s braucht sie allein in der Luft ~0,8 ms und
        // kam im ersten Test nie an (v5.19 Pilot 2).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
        esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_6M);
#pragma GCC diagnostic pop
        memset(wmPeer_, 0, 6);
        wmMasterPeer(BCAST);
        return;
    }
    esp_wifi_set_channel(cfg_.ch, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_max_tx_power(cfg_.pwr * 4);   // Einheit 0,25 dBm
    esp_now_register_recv_cb(onRecvCb);
    esp_now_register_send_cb(onSentCb);
    // 1.15.2: 6 Mbit/s statt 1 Mbit/s (wie im WM-Modus). Eine Zentrale
    // schickt jedes Buendel einzeln an jeden Teilnehmer (4 Teilnehmer =
    // 400 Pakete/s); mit 1 Mbit/s war die Luft am D1 Mini so voll, dass
    // rund 40 % der Buendel wegen der Sendebremse ausfielen. Empfangen
    // koennen alle Teile jede Rate, aeltere Firmware bleibt kompatibel.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_6M);
#pragma GCC diagnostic pop
    esp_now_peer_info_t pi = {};
    memcpy(pi.peer_addr, BCAST, 6);
    pi.channel = cfg_.ch;
    pi.ifidx   = WIFI_IF_STA;
    pi.encrypt = false;
    esp_now_add_peer(&pi);
}

// 1.10.0 Selbstheilung: Funktreiber haengt -> ESP-NOW neu starten
void FunkLink::radioRestart(const char* why) {
    restarts_++;
    lastRestartMs_ = millis();
    char en[40] = "-";
    if (lastErr_) strlcpy(en, esp_err_to_name((esp_err_t)lastErr_), sizeof(en));
    Serial.printf("Funk: Neustart ESP-NOW (%s), %lu. Mal, offen %ld, Stau %lu, letzter Fehler %s, Speicher %u\n",
                  why, (unsigned long)restarts_, (long)(int32_t)(submitCount_ - cbCount_),
                  (unsigned long)txBusy_, en, (unsigned)ESP.getFreeHeap());
    esp_now_deinit();
    if (esp_now_init() != ESP_OK) Serial.println("Funk: ESP-NOW Neustart fehlgeschlagen");
    radioStart();
    for (auto& p : peers_) {
        p.espAdded = false;
        if (p.used) peerRegister(p);
    }
    bundle_.clear();
    submitCount_ = 0;
    cbCount_ = 0;
    errRun_ = 0;
    waitSinceMs_ = lastCbMs_ = millis();
}

void FunkLink::setName(const char* name) {
    strlcpy(name_, name ? name : "", sizeof(name_));
}

bool FunkLink::begin(uint8_t role, const FunkConfig& cfg, const char* name, uint8_t crsfAddr) {
    role_ = FUNK_AUS;
    if (role != FUNK_ZENTRALE && role != FUNK_TEILNEHMER && role != FUNK_WM) return false;
    // 1.12.1: WM ohne Bindephrase gar nicht erst starten. Vorher liefen WLAN-STA,
    // ESP-NOW und die Empfangsqueue schon an (~47 KB), bevor wmBegin() abbrach.
    if (role == FUNK_WM && !cfg.uidSet) {
        Serial.println("Funk WM: keine Bindephrase eingestellt, Funk bleibt aus");
        return false;
    }
    cfg_ = cfg;
    funkConfigClamp(cfg_);
    setName(name);
    crsfAddr_ = crsfAddr;
    if (!rxQueue_) rxQueue_ = xQueueCreate(RXQ_LEN, sizeof(FunkRxItem));
    if (!rxQueue_) return false;

    // STA-Schnittstelle fuer ESP-NOW (ohne Anmelden), ein laufender AP bleibt
    wifi_mode_t m = WiFi.getMode();
    if (!(m & WIFI_MODE_STA)) WiFi.mode((wifi_mode_t)(m | WIFI_MODE_STA));
    WiFi.setSleep(false);              // kein Stromsparen = kurze Laufzeit
    if (esp_wifi_get_mac(WIFI_IF_STA, myMac_) != ESP_OK ||
        !(myMac_[0] | myMac_[1] | myMac_[2] | myMac_[3] | myMac_[4] | myMac_[5]))
        esp_read_mac(myMac_, ESP_MAC_WIFI_STA);
    if (esp_now_init() != ESP_OK) { Serial.println("Funk: ESP-NOW Start fehlgeschlagen"); return false; }
    s_funk = this;
    if (role == FUNK_WM) return wmBegin();   // 1.11.0
    radioStart();
    role_ = role;
    startMs_ = lastSecMs_ = millis();
    Serial.printf("Funk: %s, %s %u, Kanal %u, %u dBm, MAC %02X:%02X:%02X:%02X:%02X:%02X\n",
                  funkRoleName(role_), cfg_.ownUidSet ? "Bindephrase (Paket v2), Kennung ohne Wirkung" : "Kennung",
                  cfg_.id, cfg_.ch, cfg_.pwr,
                  myMac_[0], myMac_[1], myMac_[2], myMac_[3], myMac_[4], myMac_[5]);
    return true;
}

void FunkLink::wifiChanged() {
    if (!active()) return;
    // AP-Start/-Stop kann Kanal und Sendeleistung zuruecksetzen
    esp_wifi_set_channel(channel(), WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_max_tx_power(cfg_.pwr * 4);
}

// ── Gegenstellen ─────────────────────────────────────────────────────────
FunkLink::Peer* FunkLink::findPeer(const uint8_t* mac, bool create) {
    for (auto& p : peers_) if (p.used && memcmp(p.mac, mac, 6) == 0) return &p;
    if (!create) return nullptr;
    for (auto& p : peers_) if (!p.used) {
        memset(&p, 0, sizeof(p));
        p.used = true;
        memcpy(p.mac, mac, 6);
        p.role = FUNK_BRUECKE;
        return &p;
    }
    return nullptr;
}

void FunkLink::peerRegister(Peer& p) {
    if (p.espAdded) return;
    esp_now_peer_info_t pi = {};
    memcpy(pi.peer_addr, p.mac, 6);
    pi.channel = cfg_.ch;
    pi.ifidx   = WIFI_IF_STA;
    pi.encrypt = false;
    esp_err_t e = esp_now_add_peer(&pi);
    p.espAdded = (e == ESP_OK || e == ESP_ERR_ESPNOW_EXIST);
}

// Zentrale <-> Teilnehmer, Bruecken passen zu beiden
bool FunkLink::isPartner(const Peer& p) const {
    if (!p.used || !p.pinged) return false;
    if (role_ == FUNK_ZENTRALE)   return p.role != FUNK_ZENTRALE;
    if (role_ == FUNK_TEILNEHMER) return p.role != FUNK_TEILNEHMER;
    return false;
}

bool FunkLink::reachable(const Peer& p, uint32_t now) const {
    return isPartner(p) && p.espAdded && p.lastAnyMs && now - p.lastAnyMs <= REACH_MS;
}

bool FunkLink::connected() const {
    if (role_ == FUNK_WM) return wm_.connected((uint32_t)esp_timer_get_time());
    uint32_t now = millis();
    for (auto& p : peers_) if (isPartner(p) && now - p.lastAnyMs <= ALIVE_MS) return true;
    return false;
}

bool FunkLink::conflict() const {
    if (role_ != FUNK_ZENTRALE) return false;
    uint32_t now = millis();
    for (auto& p : peers_)
        if (p.used && p.pinged && p.role == FUNK_ZENTRALE && now - p.lastAnyMs <= 2000) return true;
    return false;
}

bool FunkLink::dupAddr() const {
    uint32_t now = millis();
    for (auto& p : peers_)
        if (p.used && p.pinged && p.crsfAddr && p.crsfAddr == crsfAddr_ && now - p.lastAnyMs <= 2000) return true;
    return false;
}

uint8_t FunkLink::partnerCount() const {
    if (role_ == FUNK_WM) return connected() ? 1 : 0;
    uint32_t now = millis();
    uint8_t n = 0;
    for (auto& p : peers_) if (isPartner(p) && now - p.lastAnyMs <= ALIVE_MS) n++;
    return n;
}

static float peerLoss(const FunkLink::Peer& p) {
    uint32_t tot = p.rx + p.lost;
    return tot ? 100.0f * p.lost / tot : 0.0f;
}

// 1.11.0 FUNK_WM: Verlust aus den Folgenummern der Abfragen (WmSlave::notePoll),
// je Sekunde neu. Der Master fragt nicht genau 100-mal pro Sekunde ab.

float FunkLink::worstLoss() const {
    if (role_ == FUNK_WM) return connected() ? wmLossLast_ : 0.0f;
    float w = 0;
    uint32_t now = millis();
    for (auto& p : peers_) if (isPartner(p) && now - p.lastAnyMs <= ALIVE_MS && peerLoss(p) > w) w = peerLoss(p);
    return w;
}

int8_t FunkLink::worstRssi() const {
    if (role_ == FUNK_WM) return connected() ? wmRssi_ : 0;
    int8_t w = 0;
    bool any = false;
    uint32_t now = millis();
    for (auto& p : peers_) if (isPartner(p) && now - p.lastAnyMs <= ALIVE_MS) {
        if (!any || p.rssi < w) w = p.rssi;
        any = true;
    }
    return w;
}

// ── Senden ───────────────────────────────────────────────────────────────
void FunkLink::sendFrame(const uint8_t* f, uint8_t n) {
    if (!active() || n < 4 || n > 64) return;
    if (role_ == FUNK_WM) {   // 1.11.0: in die Antwort an den Master
        if (!cfg_.back) { backDrop_++; return; }
        if (!wmUplinkAllowed(f, n)) return;
        cnt_.framesOut++;
        FunkWmFrame fr;
        fr.len = n;
        memcpy(fr.data, f, n);
        if (xQueueSend((QueueHandle_t)wmOutQ_, &fr, 0) != pdTRUE) qFull_++;
        return;
    }
    uint32_t now = millis();
    if (role_ == FUNK_ZENTRALE) elrs_.onFrame(f, n, now);  // 0x14 vom Empfaenger
    if (role_ == FUNK_TEILNEHMER && !cfg_.back) { backDrop_++; return; }   // nur empfangen
    if (f[2] == 0x16) {                                     // RC-Kanaele
        if (role_ == FUNK_ZENTRALE && cfg_.rateMs && now - lastRcSentMs_ < cfg_.rateMs) { rateDrop_++; return; }
        lastRcSentMs_ = now;
        cnt_.rcOut++;
    }
    cnt_.framesOut++;
    bool any = false, anyBundle = false;
    uint8_t pkt[FUNK_HDR_MAX + 64];
    uint8_t hl = 0;
    bool built = false;
    for (auto& p : peers_) {
        if (!reachable(p, now)) continue;
        any = true;
        if (p.caps & FUNK_CAP_BUNDLE) { anyBundle = true; continue; }   // kommt ins Buendel
        if (!built) {                       // aeltere Gegenstelle: ein Paket je Frame
            hl = funkWriteHdr(pkt, myUid(), cfg_.id, PKT_DATA, txSeq_++);
            memcpy(pkt + hl, f, n);
            built = true;
        }
        if (espSend(p.mac, pkt, hl + n, f[2] != 0x16)) cnt_.sent++;
    }
    if (!any) { noPeer_++; return; }
    if (anyBundle) {
        if (!bundle_.fits(n)) flushBundle();
        bundle_.add(f, n, now);
        if (bundle_.due(now)) flushBundle();
    }
}

// 1.10.0: Buendel an alle Gegenstellen, die es koennen
void FunkLink::flushBundle() {
    if (bundle_.empty()) { bundle_.clear(); return; }
    uint32_t now = millis();
    uint8_t pkt[FUNK_HDR_MAX + FUNK_BUNDLE_MAX];
    uint8_t hl = funkWriteHdr(pkt, myUid(), cfg_.id, PKT_BUNDLE, txSeqB_++);
    bundle_.buf[0] = (role_ == FUNK_ZENTRALE) ? elrs_.flags(now) : 0;
    memcpy(pkt + hl, bundle_.buf, bundle_.len);
    size_t len = hl + bundle_.len;
    const bool prio = bundle_.hasOther;   // 1.15.2
    bundle_.clear();
    bundlesOut_++;
    for (auto& p : peers_) {
        if (!reachable(p, now) || !(p.caps & FUNK_CAP_BUNDLE)) continue;
        if (espSend(p.mac, pkt, len, prio)) cnt_.sent++;
    }
}

uint8_t FunkLink::elrsLink() const {
    if (role_ == FUNK_WM) {   // Master meldet "Kanaele gueltig" nur bei stehendem ELRS-Link
        if (!wm_.hasMaster((uint32_t)esp_timer_get_time())) return 0;
        return wm_.valid ? 1 : 2;
    }
    uint32_t now = millis();
    if (role_ == FUNK_ZENTRALE) return funkElrsCode(elrs_.flags(now));
    uint8_t code = 0;
    for (auto& p : peers_) {
        if (!isPartner(p) || !p.elrsMs || now - p.elrsMs > FUNK_ELRS_HOLD_MS) continue;
        uint8_t c = funkElrsCode(p.elrsFlags);
        if (c == 2) return 2;
        if (c == 1) code = 1;
    }
    return code;
}

void FunkLink::sendPing() {
    uint8_t pkt[FUNK_HDR_MAX + sizeof(PingBody)];
    uint8_t hl = funkWriteHdr(pkt, myUid(), cfg_.id, PKT_PING, 0);
    PingBody* pb = (PingBody*)(pkt + hl);
    pb->tUs = micros();
    memset(pb->name, 0, sizeof(pb->name));
    strncpy(pb->name, name_, sizeof(pb->name));
    pb->role = role_;
    pb->crsfAddr = crsfAddr_;
    pb->caps = FUNK_CAP_BUNDLE;
    espSend(BCAST, pkt, hl + sizeof(PingBody));   // Rundruf: so finden sich neue Teile
}

// CRSF-Seite schreibt ganze Frames (send_packets, Router); Bytes werden zu
// Frames zusammengesetzt und je Frame gefunkt
size_t FunkLink::write(uint8_t b) { return write(&b, 1); }

size_t FunkLink::write(const uint8_t* buf, size_t len) {
    wrBytes_ += len;
    for (size_t i = 0; i < len; i++) {
        uint8_t b = buf[i];
        if (txPos_ == 1 && (b < 2 || b > 62)) { txPos_ = 0; wrResync_++; continue; }
        tx_[txPos_++] = b;
        if (txPos_ >= 2 && txPos_ >= tx_[1] + 2) {
            sendFrame(tx_, txPos_);
            txPos_ = 0;
        }
    }
    return len;
}

// ── Empfang ──────────────────────────────────────────────────────────────
void FunkLink::ringPut(const uint8_t* f, uint8_t n) {
    if (FUNK_RING - rCount_ < n) { stale_++; return; }   // CRSF-Seite liest nicht
    for (uint8_t i = 0; i < n; i++) ring_[(rHead_ + rCount_ + i) % FUNK_RING] = f[i];
    rCount_ += n;
}

int FunkLink::available() { return rCount_; }
int FunkLink::peek() { return rCount_ ? ring_[rHead_] : -1; }
int FunkLink::read() {
    if (!rCount_) return -1;
    uint8_t b = ring_[rHead_];
    rHead_ = (rHead_ + 1) % FUNK_RING;
    rCount_--;
    return b;
}

// Paketnummer pruefen und Statistik fuehren; false = doppelt
bool FunkLink::seqStep(Peer& p, uint16_t seq, bool bundle, uint32_t now) {
    bool&     have = bundle ? p.haveSeqB : p.haveSeq;
    uint16_t& last = bundle ? p.lastSeqB : p.lastSeq;
    if (have) {
        uint16_t d = (uint16_t)(seq - last);
        if (d == 0) return false;                // doppelt
        if (d > 1000) d = 1;                     // Gegenstelle neu gestartet
        if (d > 1) p.lost += d - 1;
        uint32_t gap = now - p.lastMs;
        if (gap > GAP_MS) p.dropouts++;
        if (gap > p.maxGapMs) p.maxGapMs = gap;
    }
    have = true; last = seq; p.lastMs = now;
    p.rx++; p.rxSec++;
    lastPartnerMs_ = now;
    return true;
}

// Ein Frame aus dem Funk an die CRSF-Seite geben
void FunkLink::deliver(const uint8_t* f, uint8_t n, bool backlog) {
    if (crc8d5(f + 2, f[1] - 1) != f[n - 1]) { crcErr_++; return; }
    if (f[2] == 0x16) {
        if (backlog) { stale_++; return; }       // veraltet, neuere kommen
        // 1.10.0: Zentrale meldet "ELRS-Link weg" -> keine Kanaele mehr,
        // das Modul geht in seinen Failsafe wie beim Empfaenger selbst
        if (role_ == FUNK_TEILNEHMER && elrsLink() == 2) { elrsDrop_++; return; }
    }
    ringPut(f, n);
    cnt_.framesIn++;
    if (f[2] == 0x16) cnt_.rcIn++;
}

void FunkLink::handle(const uint8_t* mac, const uint8_t* data, int len, int8_t rssi) {
    const PktHdr* h = (const PktHdr*)data;
    const uint8_t hl = data[2] == 2 ? FUNK_HDR_V2 : FUNK_HDR_V1;   // 1.12.0 (in onRecv geprueft)
    const uint8_t* body = data + hl;
    int blen = len - (int)hl;
    uint32_t now = millis();
    Peer* p = findPeer(mac, true);
    if (!p) return;
    if (!p->lastAnyMs || now - p->lastAnyMs > 2000) p->sinceMs = now;
    p->lastAnyMs = now;
    if (rssi) p->rssi = rssi;
    peerRegister(*p);

    switch (h->type) {
    case PKT_DATA: {
        if (!isPartner(*p)) break;   // z. B. Teilnehmer untereinander
        if (!seqStep(*p, h->seq, false, now)) break;
        if (blen < 4 || blen > 64 || body[1] + 2 != blen) break;
        // Rueckstau: liegen neuere Pakete in der Warteschlange, ist dieses
        // Kanal-Frame veraltet (sonst laeuft eine Verzoegerung auf)
        deliver(body, (uint8_t)blen, uxQueueMessagesWaiting((QueueHandle_t)rxQueue_) > 2);
        break;
    }
    case PKT_BUNDLE: {   // 1.10.0
        if (!isPartner(*p) || blen < 1) break;
        if (!seqStep(*p, h->seq, true, now)) break;
        bundlesIn_++;
        if (p->role != FUNK_TEILNEHMER) { p->elrsFlags = body[0]; p->elrsMs = now; }
        bool backlog = uxQueueMessagesWaiting((QueueHandle_t)rxQueue_) > 2;
        if (funkBundleEach(body, blen, [&](const uint8_t* f, uint8_t n) { deliver(f, n, backlog); }) < 0) crcErr_++;
        break;
    }
    case PKT_PING: {
        if (blen < 4) break;
        if (blen >= 20) {
            memcpy(p->name, body + 4, 16);
            p->name[16] = 0;
        }
        if (blen >= PING_OLD_LEN) {
            const PingBody* pb = (const PingBody*)body;
            p->role = (pb->role >= FUNK_ZENTRALE && pb->role <= FUNK_BRUECKE) ? pb->role : FUNK_BRUECKE;
            p->crsfAddr = pb->crsfAddr;
        } else {
            p->role = FUNK_BRUECKE;   // Funk-Bruecke v0.1.x
            p->crsfAddr = 0;
        }
        p->caps = (blen >= (int)sizeof(PingBody)) ? ((const PingBody*)body)->caps : 0;
        p->pinged = true;
        // Antwort fuer die Laufzeitmessung der Bruecke
        uint8_t pkt[FUNK_HDR_MAX + sizeof(PongBody)];
        uint8_t ohl = funkWriteHdr(pkt, myUid(), cfg_.id, PKT_PONG, 0);
        PongBody* pb = (PongBody*)(pkt + ohl);
        memcpy(pb->to, mac, 6);
        memcpy(&pb->tUs, body, 4);
        if (p->espAdded) espSend(mac, pkt, ohl + sizeof(PongBody), true);
        break;
    }
    default:
        break;   // PKT_PONG: keine eigene Laufzeitmessung
    }
}

void FunkLink::everySecond() {
    cntLast_.framesOut = cnt_.framesOut - cntSec_.framesOut;
    cntLast_.framesIn  = cnt_.framesIn  - cntSec_.framesIn;
    cntLast_.rcOut     = cnt_.rcOut     - cntSec_.rcOut;
    cntLast_.rcIn      = cnt_.rcIn      - cntSec_.rcIn;
    cntLast_.sent      = cnt_.sent      - cntSec_.sent;
    cntSec_ = cnt_;
    uint32_t now = millis();
    for (auto& p : peers_) {
        if (!p.used) continue;
        p.rxSecLast = p.rxSec; p.rxSec = 0;
        // lange still: Platz freigeben (z. B. ausgeschaltete Bruecke)
        if (now - p.lastAnyMs > 60000) {
            if (p.espAdded) esp_now_del_peer(p.mac);
            p.used = false;
        }
    }
}

void FunkLink::loop() {
    if (!active()) return;
    if (role_ == FUNK_WM) { wmLoop(); return; }
    FunkRxItem it;
    int budget = 8;   // loop() bleibt bedienbar, Rest beim naechsten Mal
    while (budget-- > 0 && xQueueReceive((QueueHandle_t)rxQueue_, &it, 0) == pdTRUE)
        handle(it.mac, it.data, it.len, it.rssi);
    uint32_t now = millis();
    if (bundle_.due(now)) flushBundle();
    if (now - lastPingMs_ >= PING_MS) { lastPingMs_ = now; sendPing(); }
    if (now - lastSecMs_ >= 1000) { lastSecMs_ += 1000; everySecond(); }
    // 1.10.0 Selbstheilung (1.15.1: nur bei echtem Haenger, hoechstens alle 10 s)
    // Quittungen offen und seit ACK_WAIT_MS keine einzige mehr gekommen
    now = millis();
    if (restarts_ && now - lastRestartMs_ < RESTART_GAP_MS) return;
    if ((int32_t)(submitCount_ - cbCount_) > 0 && now - waitSinceMs_ >= ACK_WAIT_MS &&
        (int32_t)(now - lastCbMs_) >= (int32_t)ACK_WAIT_MS) radioRestart("keine Quittung");
    else if (errRun_ >= ERR_RUN_MAX) radioRestart("Sendefehler");
}

void FunkLink::resetStats() {
    for (auto& p : peers_) {
        if (!p.used) continue;
        p.rx = p.lost = p.dropouts = p.maxGapMs = 0;
    }
    noAck_ = qFull_ = 0;
    txBusy_ = 0;
    sendErr_ = crcErr_ = stale_ = rateDrop_ = 0;
    wrBytes_ = wrResync_ = backDrop_ = noPeer_ = 0;
    bundlesOut_ = bundlesIn_ = elrsDrop_ = 0;
    cnt_.sent = cntSec_.sent = 0;
    wmReplies_ = wmFail_ = wmMissed_ = wmBad_ = wmInFull_ = wmDrops_ = wmMaxGapMs_ = 0;
}

// ── JSON ─────────────────────────────────────────────────────────────────
static String macText(const uint8_t* m) {
    char b[18];
    snprintf(b, sizeof(b), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
    return String(b);
}
static String hexAddr(uint8_t a) {
    if (!a) return "-";
    char b[6];
    snprintf(b, sizeof(b), "0x%02X", a);
    return String(b);
}
static String jsonText(const char* s) {
    String o;
    for (; *s; s++) {
        char c = *s;
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if ((uint8_t)c >= 0x20) o += c;
    }
    return o;
}
static String upText(uint32_t ms) {
    uint32_t s = ms / 1000;
    if (s < 60)   return String(s) + " s";
    if (s < 3600) return String(s / 60) + " min";
    return String(s / 3600) + " h " + String((s / 60) % 60) + " min";
}

String FunkLink::summaryJson() const {
    if (!active()) return "null";
    String j = "{\"role\":\"" + String(funkRoleName(role_)) + "\"";
    j += ",\"connected\":" + String(connected() ? "true" : "false");
    j += ",\"peers\":" + String(partnerCount());
    j += ",\"loss\":" + String(worstLoss(), 1);
    j += ",\"rssi\":" + String(worstRssi());
    j += ",\"conflict\":" + String(conflict() ? "true" : "false");
    j += ",\"dup_addr\":" + String(dupAddr() ? "true" : "false");
    j += ",\"elrs\":" + String(elrsLink()) + "}";
    return j;
}

String FunkLink::statusJson() const {
    if (!active()) return "{\"role\":null}";
    if (role_ == FUNK_WM) return wmStatusJson();
    uint32_t now = millis();
    String j = "{\"role\":\"" + String(funkRoleName(role_)) + "\"";
    j += ",\"name\":\"" + jsonText(name_) + "\"";
    j += ",\"addr_nr\":" + String(crsfAddr_ >= 0xC0 ? crsfAddr_ - 0xC0 : 0);
    j += ",\"addr\":\"" + hexAddr(crsfAddr_) + "\",\"mac\":\"" + macText(myMac_) + "\"";
    j += ",\"id\":" + String(cfg_.id) + ",\"ch\":" + String(cfg_.ch) + ",\"pwr\":" + String(cfg_.pwr);
    j += ",\"rate\":" + String(cfg_.rateMs) + ",\"back\":" + String(cfg_.back ? "true" : "false");
    j += ",\"connected\":" + String(connected() ? "true" : "false");
    uint32_t lostMs = lastPartnerMs_ ? now - lastPartnerMs_ : now - startMs_;
    j += ",\"lost_ms\":" + String(lostMs);
    j += ",\"loss\":" + String(worstLoss(), 1) + ",\"rssi\":" + String(worstRssi());
    j += ",\"conflict\":" + String(conflict() ? "true" : "false");
    j += ",\"dup_addr\":" + String(dupAddr() ? "true" : "false");
    j += ",\"own\":{\"ch_cable\":" + String(cntLast_.rcOut) + ",\"ch_funk\":" + String(cntLast_.rcIn);
    j += ",\"frames_out\":" + String(cntLast_.framesOut) + ",\"frames_in\":" + String(cntLast_.framesIn);
    j += ",\"sent\":" + String(cntLast_.sent) + ",\"noack\":" + String(noAck_);
    j += ",\"qfull\":" + String(qFull_) + ",\"senderr\":" + String(sendErr_);
    j += ",\"crc\":" + String(crcErr_) + ",\"stale\":" + String(stale_) + ",\"rate_drop\":" + String(rateDrop_) + "}";
    // 1.10.0: ELRS-Link (0 unbekannt, 1 steht, 2 weg), Buendel, Neustarts
    j += ",\"elrs\":" + String(elrsLink()) + ",\"restarts\":" + String(restarts_);
    j += ",\"txbusy\":" + String(txBusy_) + ",\"lasterr\":\"" + String(lastErr_ ? esp_err_to_name((esp_err_t)lastErr_) : "") + "\"";
    j += ",\"bundles_out\":" + String(bundlesOut_) + ",\"bundles_in\":" + String(bundlesIn_);
    j += ",\"elrs_drop\":" + String(elrsDrop_);
    // 1.5.1: Gesamtzaehler seit Start bzw. Zuruecksetzen
    j += ",\"total\":{\"frames_out\":" + String(cnt_.framesOut) + ",\"frames_in\":" + String(cnt_.framesIn);
    j += ",\"sent\":" + String(cnt_.sent) + ",\"wr_bytes\":" + String(wrBytes_) + ",\"wr_resync\":" + String(wrResync_);
    j += ",\"back_drop\":" + String(backDrop_) + ",\"no_peer\":" + String(noPeer_) + "}";
    j += ",\"peers\":[";
    bool first = true;
    for (auto& p : peers_) {
        if (!p.used) continue;
        if (!first) j += ",";
        first = false;
        bool alive = now - p.lastAnyMs <= ALIVE_MS;
        j += "{\"name\":\"" + jsonText(p.name[0] ? p.name : "?") + "\"";
        j += ",\"role\":\"" + String(funkRoleName(p.role)) + "\"";
        j += ",\"partner\":" + String(isPartner(p) ? "true" : "false");
        j += ",\"addr\":\"" + hexAddr(p.crsfAddr) + "\",\"mac\":\"" + macText(p.mac) + "\"";
        j += ",\"pps\":" + String(p.rxSecLast) + ",\"loss\":" + String(peerLoss(p), 1);
        j += ",\"rssi\":" + String(p.rssi) + ",\"alive\":" + String(alive ? "true" : "false");
        j += ",\"drops\":" + String(p.dropouts) + ",\"gap\":" + String(p.maxGapMs);
        j += ",\"bundle\":" + String((p.caps & FUNK_CAP_BUNDLE) ? "true" : "false");
        j += ",\"up\":\"" + (alive ? upText(now - p.sinceMs) : String("weg")) + "\"}";
    }
    j += "]}";
    return j;
}

// ── 1.11.0 FUNK_WM: Teilnehmer an Wilhelm Meiers ESP-NOW-Master (v5, seit 1.11.1 auch v6)
static constexpr int      WM_PKTQ_LEN   = 6;
static constexpr int      WM_FRAMEQ_LEN = 24;

static void wmTaskEntry(void* arg) { static_cast<FunkLink*>(arg)->wmWorker(); }
static void wmTimerCb(void* arg) {
    TaskHandle_t t = (TaskHandle_t)arg;
    if (t) xTaskNotifyGive(t);
}

bool FunkLink::wmMasterFound() const { return wm_.hasMaster((uint32_t)esp_timer_get_time()); }

// Gegenstelle (Master oder Rundruf) mit Kanal 0 = aktueller Kanal
// eintragen. Ein alter Master wird entfernt. Die Rate (6 Mbit/s) setzt
// radioStart() fuer alle Gegenstellen.
void FunkLink::wmMasterPeer(const uint8_t* mac) {
    if (mac != BCAST) {
        static const uint8_t zero[6] = {0, 0, 0, 0, 0, 0};
        if (!memcmp(wmPeer_, mac, 6)) return;
        if (memcmp(wmPeer_, zero, 6) && esp_now_is_peer_exist(wmPeer_)) esp_now_del_peer(wmPeer_);
        memcpy(wmPeer_, mac, 6);
    }
    if (esp_now_is_peer_exist(mac)) return;
    esp_now_peer_info_t pi = {};
    memcpy(pi.peer_addr, mac, 6);
    pi.channel = 0;
    pi.ifidx   = WIFI_IF_STA;
    pi.encrypt = false;
    if (esp_now_add_peer(&pi) != ESP_OK) { sendErr_++; return; }
}

bool FunkLink::wmBegin() {
    if (!cfg_.uidSet) {
        Serial.println("Funk WM: keine Bindephrase eingestellt, Funk bleibt aus");
        return false;
    }
    if (!wmPktQ_) wmPktQ_ = xQueueCreate(WM_PKTQ_LEN, sizeof(FunkWmRx));
    if (!wmInQ_)  wmInQ_  = xQueueCreate(WM_FRAMEQ_LEN, sizeof(FunkWmFrame));
    if (!wmOutQ_) wmOutQ_ = xQueueCreate(WM_FRAMEQ_LEN, sizeof(FunkWmFrame));
    if (!wmPktQ_ || !wmInQ_ || !wmOutQ_) return false;
    wmCh_ = cfg_.ch;
    wm_.reset(cfg_.uid, myMac_, esp_random());
    startMs_ = lastSecMs_ = millis();
    wmScanAt_ = (uint32_t)esp_timer_get_time();
    if (!wmTask_) {
        // Hoehere Prioritaet als loop(): die Antwort muss 200-800 us nach
        // der Abfrage raus, egal was das Modul gerade tut
        xTaskCreate(wmTaskEntry, "funk_wm", 4096, this, 10, (TaskHandle_t*)&wmTask_);
        esp_timer_create_args_t ta = {};
        ta.callback = wmTimerCb;
        ta.arg = wmTask_;
        ta.name = "funk_wm";
        if (wmTask_) esp_timer_create(&ta, (esp_timer_handle_t*)&wmTimer_);
    }
    if (!wmTask_ || !wmTimer_) return false;
    role_ = FUNK_WM;   // erst jetzt: die Callbacks verteilen nach Rolle
    radioStart();
    char u[18];
    funkUidText(cfg_, u);
    Serial.printf("Funk: WM-Teilnehmer (Protokoll v5/v6), UID %s, Start Kanal %u, %u dBm, MAC %02X:%02X:%02X:%02X:%02X:%02X\n",
                  u, (unsigned)wmCh_, cfg_.pwr, myMac_[0], myMac_[1], myMac_[2], myMac_[3], myMac_[4], myMac_[5]);
    return true;
}

// Platz oder Master neu: alte Frames gehoeren nicht mehr dazu
void FunkLink::wmClear() {
    xQueueReset((QueueHandle_t)wmOutQ_);
    wmPayLen_ = 0;
    wmPaySent_ = false;
}

void FunkLink::wmHandle(const FunkWmRx& it) {
    WmPoll p;
    int r = wm_.accept(it.mac, it.data, it.len, it.t, p);
    if (!r) { wmBad_++; return; }
    if (it.rssi) wmRssi_ = it.rssi;
    if (r == 2) { wmClear(); wmMasterPeer(it.mac); }
    if (p.kind != WM_KIND_CYCLE) return;
    uint32_t ms = millis();
    uint32_t gap = wmLastMs_ ? ms - wmLastMs_ : 0;
    if (!wmLastMs_ || gap > 2000) wmSinceMs_ = ms;
    else {
        if (gap > GAP_MS) wmDrops_++;
        if (gap > wmMaxGapMs_) wmMaxGapMs_ = gap;
    }
    wmLastMs_ = ms;
    wmCycSec_++;
    // Erstes Frame = Kanaele (nur wenn der Master gueltige hat, sonst
    // bleibt das Modul im Failsafe), dann erweiterte Frames fuer uns
    const uint8_t* f = p.frames;
    size_t left = p.framesLen;
    bool first = true;
    while (left >= 4) {
        uint8_t n = (uint8_t)(f[1] + 2);
        FunkWmFrame fr;
        fr.len = 0;
        if (first) {
            if (p.valid) fr.len = wmPlainRcFrame(f, n, fr.data);
            else elrsDrop_++;
        } else if (wmForUs(f, n)) {
            fr.len = n;
            memcpy(fr.data, f, n);
        }
        if (fr.len && xQueueSend((QueueHandle_t)wmInQ_, &fr, 0) != pdTRUE) wmInFull_++;
        first = false;
        f += n; left -= n;
    }
}

void FunkLink::wmTransmit(uint32_t now) {
    bool join = wm_.joining();
    uint8_t buf[WM_REPLY_HEADER + WM_MAX_PAYLOAD];
    size_t n = wm_.header(buf);
    if (!join) {
        // Frames bleiben im Puffer, bis eine Antwort quittiert ist
        FunkWmFrame fr;
        while (xQueuePeek((QueueHandle_t)wmOutQ_, &fr, 0) == pdTRUE && wmPayLen_ + fr.len <= WM_MAX_PAYLOAD) {
            xQueueReceive((QueueHandle_t)wmOutQ_, &fr, 0);
            memcpy(wmPay_ + wmPayLen_, fr.data, fr.len);
            wmPayLen_ += fr.len;
        }
        memcpy(buf + n, wmPay_, wmPayLen_);
        n += wmPayLen_;
    }
    const uint8_t* dst = join ? BCAST : wm_.master;
    if (esp_now_send(dst, buf, n) == ESP_OK) {
        wmSubmitted_ = true;
        wmSubmitAt_ = now;
        wmPaySent_ = !join && wmPayLen_ > 0;
        wmReplies_++;
        wmRepSec_++;
        if (wmPaySent_) cnt_.sent++;
    } else {
        sendErr_++;
    }
}

// Quittung bleibt aus: ESP-NOW neu starten, Master neu suchen
void FunkLink::wmRadioRestart() {
    restarts_++;
    Serial.printf("Funk WM: Neustart ESP-NOW (keine Quittung), %lu. Mal\n", (unsigned long)restarts_);
    esp_timer_stop((esp_timer_handle_t)wmTimer_);
    esp_now_deinit();
    if (esp_now_init() != ESP_OK) Serial.println("Funk WM: ESP-NOW Neustart fehlgeschlagen");
    xQueueReset((QueueHandle_t)wmPktQ_);
    wmSentFlag_ = false;
    wmSubmitted_ = false;
    wm_.reset(cfg_.uid, myMac_, esp_random());
    wmClear();
    radioStart();
}

void FunkLink::wmWorker() {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5));
        if (wmSentFlag_) {
            wmSentFlag_ = false;
            if (wmSubmitted_) {
                wmSubmitted_ = false;
                if (wmSentOk_) { if (wmPaySent_) wmPayLen_ = 0; }
                else { wmFail_++; noAck_++; }
                wmPaySent_ = false;
            }
        }
        FunkWmRx it;
        for (int i = 0; i < WM_PKTQ_LEN && xQueueReceive((QueueHandle_t)wmPktQ_, &it, 0) == pdTRUE; i++)
            wmHandle(it);
        uint32_t now = (uint32_t)esp_timer_get_time();
        if (wm_.expire(now)) wmClear();
        if (wmSubmitted_ && now - wmSubmitAt_ >= WM_SEND_TIMEOUT_US) { wmRadioRestart(); continue; }
        int st = wm_.replyState(now);
        if (st == 1) {
            if (wmSubmitted_) wmMissed_++;      // vorige Antwort noch unterwegs
            else wmTransmit(now);
        } else if (st < 0) {
            wmMissed_++;
        } else if (wm_.replyDue) {
            esp_timer_stop((esp_timer_handle_t)wmTimer_);
            esp_timer_start_once((esp_timer_handle_t)wmTimer_, wm_.waitUs(now));
        }
        // Kanalsuche: ohne Master alle 250 ms den naechsten Kanal (1-13),
        // aber nicht, solange das WLAN des Moduls an ist (sonst springt der AP
        // mit und Laptop/Handy verlieren die Verbindung). 1.12.1
        if (!wm_.hasMaster(now) && wmScanOk_ && !wmSubmitted_ && now - wmScanAt_ >= WM_SCAN_DWELL_US) {
            wmScanAt_ = now;
            uint8_t ch = wmCh_ >= 13 ? 1 : wmCh_ + 1;
            if (esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE) == ESP_OK) wmCh_ = ch;
        } else if (wm_.hasMaster(now)) {
            wmScanAt_ = now;
        }
    }
}

void FunkLink::wmLoop() {
    FunkWmFrame fr;
    for (int i = 0; i < WM_FRAMEQ_LEN && xQueueReceive((QueueHandle_t)wmInQ_, &fr, 0) == pdTRUE; i++) {
        ringPut(fr.data, fr.len);
        cnt_.framesIn++;
        if (fr.data[2] == 0x16) cnt_.rcIn++;
    }
    uint32_t now = millis();
    if (wm_.slot != WM_NO_SLOT && wmLastMs_) lastPartnerMs_ = wmLastMs_;
    if (now - wmScanAllowMs_ >= 500) {   // WLAN an? Dann Kanal nicht wechseln (1.12.1)
        wmScanAllowMs_ = now;
        wmScanOk_ = !(WiFi.getMode() & WIFI_MODE_AP);
    }
    if (now - lastSecMs_ >= 1000) {
        lastSecMs_ += 1000;
        everySecond();
        wmCycLast_ = wmCycSec_; wmCycSec_ = 0;
        uint32_t pl = wm_.polls, mi = wm_.pollsMissed;   // 32 bit: atomar gelesen
        uint32_t dp = pl - wmPollMark_, dm = mi - wmMissMark_;
        wmPollMark_ = pl; wmMissMark_ = mi;
        wmLossLast_ = (dp + dm) ? 100.0f * dm / (dp + dm) : 0.0f;
        wmRepLast_ = wmRepSec_; wmRepSec_ = 0;
    }
}

// Mit snprintf statt String-Verkettung: spart rund 2,5 kB Flash (C3 ist knapp)
String FunkLink::wmStatusJson() const {
    uint32_t now = millis();
    uint32_t us = (uint32_t)esp_timer_get_time();
    bool con = wm_.connected(us), found = wm_.hasMaster(us);
    char u[18], mac[18], mm[18], peer[300];
    funkUidText(cfg_, u);
    snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X", myMac_[0], myMac_[1], myMac_[2], myMac_[3], myMac_[4], myMac_[5]);
    peer[0] = 0;
    if (found) {
        bool alive = wmLastMs_ && now - wmLastMs_ <= ALIVE_MS;
        char a[24];
        if (wm_.slot == WM_NO_SLOT) snprintf(a, sizeof(a), "meldet an");
        else snprintf(a, sizeof(a), "Platz %u = 0x%02X", (unsigned)wm_.slot + 1, 0xD0 + wm_.slot);
        const uint8_t* m = wm_.master;
        snprintf(mm, sizeof(mm), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
        String up = alive ? upText(now - wmSinceMs_) : String("weg");
        snprintf(peer, sizeof(peer),
                 "{\"name\":\"WM-Master (ELRS)\",\"role\":\"Zentrale\",\"partner\":true,\"addr\":\"%s\",\"mac\":\"%s\","
                 "\"pps\":%lu,\"loss\":%.1f,\"rssi\":%d,\"alive\":%s,\"drops\":%lu,\"gap\":%lu,\"bundle\":true,\"up\":\"%s\"}",
                 a, mm, (unsigned long)wmCycLast_, con ? wmLossLast_ : 100.0f, (int)wmRssi_,
                 alive ? "true" : "false", (unsigned long)wmDrops_, (unsigned long)wmMaxGapMs_, up.c_str());
    }
    uint32_t lostMs = wmLastMs_ ? now - wmLastMs_ : now - startMs_;
    static char j[1400];   // nur aus dem Web-Handler (loop-Task)
    snprintf(j, sizeof(j),
             "{\"role\":\"%s\",\"name\":\"%s\",\"addr_nr\":%u,\"addr\":\"%s\",\"mac\":\"%s\",\"id\":0,\"ch\":%u,\"pwr\":%u,"
             "\"rate\":10,\"back\":%s,\"connected\":%s,\"lost_ms\":%lu,\"loss\":%.1f,\"rssi\":%d,\"conflict\":false,\"dup_addr\":false,"
             "\"own\":{\"ch_cable\":0,\"ch_funk\":%lu,\"frames_out\":%lu,\"frames_in\":%lu,\"sent\":%lu,\"noack\":%lu,"
             "\"qfull\":%lu,\"senderr\":%lu,\"crc\":%lu,\"stale\":%lu,\"rate_drop\":0},"
             "\"elrs\":%u,\"restarts\":%lu,\"bundles_out\":%lu,\"bundles_in\":%lu,\"elrs_drop\":%lu,"
             "\"wm\":{\"uid\":\"%s\",\"found\":%s,\"slot\":%d,\"valid\":%s,\"scan\":%s,\"joins\":%lu,\"missed\":%lu,\"bad\":%lu},"
             "\"total\":{\"frames_out\":%lu,\"frames_in\":%lu,\"sent\":%lu,\"wr_bytes\":%lu,\"wr_resync\":%lu,\"back_drop\":%lu,\"no_peer\":%lu},"
             "\"peers\":[%s]}",
             funkRoleName(role_), jsonText(name_).c_str(), (unsigned)(crsfAddr_ >= 0xC0 ? crsfAddr_ - 0xC0 : 0),
             hexAddr(crsfAddr_).c_str(), mac, (unsigned)wmCh_, (unsigned)cfg_.pwr,
             cfg_.back ? "true" : "false", con ? "true" : "false", (unsigned long)lostMs, worstLoss(), (int)worstRssi(),
             (unsigned long)cntLast_.rcIn, (unsigned long)cntLast_.framesOut, (unsigned long)cntLast_.framesIn,
             (unsigned long)wmRepLast_, (unsigned long)wmFail_, (unsigned long)(qFull_ + wmInFull_), (unsigned long)sendErr_,
             (unsigned long)wmBad_, (unsigned long)wmMissed_,
             (unsigned)elrsLink(), (unsigned long)restarts_, (unsigned long)wmReplies_, (unsigned long)wm_.cycles, (unsigned long)elrsDrop_,
             u, found ? "true" : "false", wm_.slot == WM_NO_SLOT ? -1 : (int)wm_.slot, wm_.valid ? "true" : "false",
             (!found && wmScanOk_) ? "true" : "false", (unsigned long)wm_.joins, (unsigned long)wmMissed_, (unsigned long)wmBad_,
             (unsigned long)cnt_.framesOut, (unsigned long)cnt_.framesIn, (unsigned long)cnt_.sent, (unsigned long)wrBytes_,
             (unsigned long)wrResync_, (unsigned long)backDrop_, (unsigned long)noPeer_, peer);
    return String(j);
}

void FunkLink::registerWeb(WebServer& server) {
    WebServer* sv = &server;
    server.on("/api/funk", HTTP_GET, [this, sv]() {
        sv->sendHeader("Cache-Control", "no-cache");
        sv->send(200, "application/json", statusJson());
    });
    server.on("/api/funk/reset", HTTP_POST, [this, sv]() {
        resetStats();
        sv->send(200, "application/json", "{\"ok\":true}");
    });
}
#endif
