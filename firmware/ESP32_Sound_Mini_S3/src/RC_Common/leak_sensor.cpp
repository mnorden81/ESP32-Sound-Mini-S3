// leak_sensor.cpp - RC_Common, siehe leak_sensor.h
#include "leak_sensor.h"
#include "lua_menu.h"

void leakSanitize(LeakConfig& c) {
    if (c.mode >= LEAK_MODE_COUNT) c.mode = 0;
    if (c.alarmSec < 1 || c.alarmSec > 30) c.alarmSec = LEAK_DEFAULT.alarmSec;
    if (c.teleId > 31) c.teleId = LEAK_DEFAULT.teleId;
    if (c.thr >= LEAK_THR_COUNT) c.thr = LEAK_DEFAULT.thr;
}

// ── Lua ────────────────────────────────────────────────────────────────
// 1.13.0: ein Hook-Satz je Platz. LuaItem.arg = Platz * 8 + Feld
// (Feld 0 Versorgung, 1 Alarm nach, 2 Telemetrie ID, 3 testen, 4 Schwelle).
static const LeakLuaHooks* s_lua[LEAK_SLOTS] = {nullptr, nullptr};

static const LeakLuaHooks* luaLeakHooks(uint8_t a) {
    uint8_t s = a >> 3;
    return s < LEAK_SLOTS ? s_lua[s] : nullptr;
}
static uint8_t luaLeakGet(uint8_t a) {
    const LeakLuaHooks* h = luaLeakHooks(a);
    if (!h || !h->cfg) return 0;
    const LeakConfig& c = *h->cfg;
    switch (a & 7) {
        case 0: return c.mode;
        case 1: return c.alarmSec;
        case 2: return c.teleId;
        case 3: return leakTestActive(a >> 3) ? 1 : 0;
        default: return c.thr;
    }
}
static void luaLeakSet(uint8_t a, uint8_t v) {
    uint8_t i = a & 7;
    if (i == 3) { leakTest(v ? 10000 : 0, a >> 3); return; }
    const LeakLuaHooks* h = luaLeakHooks(a);
    if (!h || !h->cfg) return;
    LeakConfig& c = *h->cfg;
    if (i == 0) c.mode = v; else if (i == 1) c.alarmSec = v; else if (i == 2) c.teleId = v; else c.thr = v;
    leakSanitize(c);
    if (h->save) h->save();
}
static void luaLeakView(uint8_t a, LuaView& v, char*) {
    const LeakLuaHooks* h = luaLeakHooks(a);
    if (!h || !h->selected || !h->selected()) v.hidden = true;
}
// 1.14.1: Schwelle wirkt bei Modul S8050 nicht, dann ausgeblendet
static void luaLeakViewThr(uint8_t a, LuaView& v, char* buf) {
    luaLeakView(a, v, buf);
    const LeakLuaHooks* h = luaLeakHooks(a);
    if (h && h->cfg && h->cfg->mode == 2) v.hidden = true;
}
static void luaLeakViewState(uint8_t a, LuaView& v, char* buf) {
    luaLeakView(a, v, buf);
    v.text = leakIsActive(a >> 3) ? leakStateText(a >> 3) : "nach Neustart aktiv";
}

// Feldnamen: ohne Buchstaben (wie bis 1.12), Port B, Port C
static const char* const LEAK_LUA_NAMES[18] = {
    "Leck Versorgung",   "Leck Alarm nach",   "Leck Telemetrie ID",   "Leck Status",   "Leck testen",   "Leck Schwelle",
    "Leck B Versorgung", "Leck B Alarm nach", "Leck B Telemetrie ID", "Leck B Status", "Leck B testen", "Leck B Schwelle",
    "Leck C Versorgung", "Leck C Alarm nach", "Leck C Telemetrie ID", "Leck C Status", "Leck C testen", "Leck C Schwelle"};

void leakLuaAdd(LuaMenu& m, uint8_t id, uint8_t parent, const LeakLuaHooks* hooks, uint8_t slot, char port) {
    if (slot >= LEAK_SLOTS) return;
    s_lua[slot] = hooks;
    uint8_t n = port == 'B' ? 6 : port == 'C' ? 12 : 0;
    uint8_t a = slot * 8;
    m.select(id,     parent, LEAK_LUA_NAMES[n],     LEAK_MODE_OPTIONS, luaLeakGet, luaLeakSet, a)->view = luaLeakView;
    m.u8(id + 1,     parent, LEAK_LUA_NAMES[n + 1], 1, 30, "s", luaLeakGet, luaLeakSet, a + 1)->view = luaLeakView;
    m.u8(id + 2,     parent, LEAK_LUA_NAMES[n + 2], 0, 31, "", luaLeakGet, luaLeakSet, a + 2)->view = luaLeakView;
    LuaItem* st = m.info(id + 3, parent, LEAK_LUA_NAMES[n + 3], "");
    st->arg = a; st->view = luaLeakViewState;
    m.select(id + 4, parent, LEAK_LUA_NAMES[n + 4], "Aus;10 s", luaLeakGet, luaLeakSet, a + 3)->view = luaLeakView;
    m.select(id + 5, parent, LEAK_LUA_NAMES[n + 5], LEAK_THR_OPTIONS, luaLeakGet, luaLeakSet, a + 4)->view = luaLeakViewThr;
}

#ifdef ARDUINO
#include "CRSF_ESP32/crsf_esp32.h"
#include "web_common.h"

struct LeakState {
    const LeakConfig* cfg;
    bool     active;
    uint8_t  rx, tx;
    bool     charging;
    unsigned long start;
    bool     wet, alarm;
    uint8_t  wetCnt, dryCnt;
    int32_t  mv;
    uint32_t alarms;
    unsigned long testUntil;
};
static LeakState s_leak[LEAK_SLOTS] = {
    {&LEAK_DEFAULT,  false, 0, 0, false, 0, false, false, 0, 0, -1, 0, 0},
    {&LEAK_DEFAULT2, false, 0, 0, false, 0, false, false, 0, 0, -1, 0, 0}};

static constexpr unsigned long LEAK_INTERVAL_MS = 1000;

static bool isAdc1(uint8_t pin) {
#if defined(CONFIG_IDF_TARGET_ESP32S3)
    return pin >= 1 && pin <= 10;
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
    return pin <= 4;
#elif defined(CONFIG_IDF_TARGET_ESP32)
    return pin >= 32 && pin <= 39;
#else
    return false;
#endif
}

static LeakState* slotOf(uint8_t slot) { return slot < LEAK_SLOTS ? &s_leak[slot] : nullptr; }

void leakUseConfig(const LeakConfig* cfg, uint8_t slot) {
    LeakState* s = slotOf(slot);
    if (s) s->cfg = cfg ? cfg : (slot ? &LEAK_DEFAULT2 : &LEAK_DEFAULT);
}

void leakInit(uint8_t rx, uint8_t tx, uint8_t slot) {
    LeakState* s = slotOf(slot);
    if (!s) return;
    s->rx = rx; s->tx = tx; s->active = true;
    pinMode(s->tx, OUTPUT); digitalWrite(s->tx, LOW);
    pinMode(s->rx, OUTPUT); digitalWrite(s->rx, LOW);
    s->start = millis() + slot * 500UL;   // zwei Fuehler messen versetzt
}

static void leakUpdateSlot(uint8_t slot) {
    LeakState& s = s_leak[slot];
    if (!s.active) return;
    unsigned long now = millis();
    if (!s.charging) {
        if ((long)(now - s.start) < (long)LEAK_INTERVAL_MS) return;
        s.start = now;
        s.charging = true;
        if (s.cfg->mode == 2) {           // 1.14.0: Modul S8050, Pull-down haelt S trocken sicher auf 0 V
            pinMode(s.rx, INPUT_PULLDOWN);
            digitalWrite(s.tx, HIGH);
        } else if (s.cfg->mode == 1) {    // TX als VCC
            pinMode(s.rx, INPUT);
            digitalWrite(s.tx, HIGH);
        } else {                          // ohne VCC: interner Pull-up
            digitalWrite(s.tx, LOW);
            pinMode(s.rx, INPUT_PULLUP);
        }
        return;
    }
    if (now - s.start < (s.cfg->mode == 1 ? 250UL : 50UL)) return;
    s.charging = false;
    bool low = digitalRead(s.rx) == LOW;
    s.mv = isAdc1(s.rx) ? (int32_t)analogReadMilliVolts(s.rx) : -1;
    if (s.cfg->mode == 2) {               // 1.14.0: Modul S8050, hoch = nass
        s.wet = s.mv >= 0 ? (s.mv >= LEAK_S8050_MV) : !low;
    } else {
        int32_t thrMv = leakThrMilliVolts(s.cfg->thr);   // Spannungsschwelle
        s.wet = (s.mv >= 0 && thrMv > 0) ? (s.mv < thrMv) : low;
    }
    digitalWrite(s.tx, LOW);
    pinMode(s.rx, OUTPUT);
    digitalWrite(s.rx, LOW);              // Fuehler spannungslos

    if (s.wet) { s.dryCnt = 0; if (s.wetCnt < 255) s.wetCnt++; }
    else       { s.wetCnt = 0; if (s.dryCnt < 255) s.dryCnt++; }
    if (!s.alarm && s.wetCnt >= s.cfg->alarmSec) {
        s.alarm = true; s.alarms++;
        Serial.printf("LECK-ALARM: Wasser am Fuehler (RX=%d)\n", s.rx);
    } else if (s.alarm && s.dryCnt >= s.cfg->alarmSec) {
        s.alarm = false;
        Serial.printf("Leck-Alarm vorbei (RX=%d)\n", s.rx);
    }
}

void leakUpdate() {
    for (uint8_t i = 0; i < LEAK_SLOTS; i++) leakUpdateSlot(i);
}

bool leakTestActive(uint8_t slot) {
    LeakState* s = slotOf(slot);
    return s && s->testUntil && (long)(s->testUntil - millis()) > 0;
}
void leakTest(uint32_t ms, uint8_t slot) {
    LeakState* s = slotOf(slot);
    if (s) s->testUntil = ms ? millis() + ms : 0;
}

void leakTelemetry(CRSF& crsf) {
    static unsigned long last = 0;
    if (!leakAnyActive()) return;
    unsigned long now = millis();
    if (now - last < 1000) return;
    last = now;
    for (uint8_t i = 0; i < LEAK_SLOTS; i++) {
        const LeakState& s = s_leak[i];
        if (s.active) crsf.send_tele_Temp(s.cfg->teleId, {leakAlarm(i) ? 1000 : 0, s.wet ? 1000 : 0});
    }
}

bool     leakIsActive(uint8_t slot)   { LeakState* s = slotOf(slot); return s && s->active; }
bool     leakAnyActive()              { for (uint8_t i = 0; i < LEAK_SLOTS; i++) if (s_leak[i].active) return true; return false; }
bool     leakWet(uint8_t slot)        { LeakState* s = slotOf(slot); return s && s->wet; }
bool     leakAlarm(uint8_t slot)      { LeakState* s = slotOf(slot); return s && (s->alarm || leakTestActive(slot)); }
int32_t  leakMilliVolts(uint8_t slot) { LeakState* s = slotOf(slot); return s ? s->mv : -1; }
uint32_t leakAlarmCount(uint8_t slot) { LeakState* s = slotOf(slot); return s ? s->alarms : 0; }
uint8_t  leakWetCount(uint8_t slot)   { LeakState* s = slotOf(slot); return s ? s->wetCnt : 0; }
const char* leakStateText(uint8_t slot) {
    LeakState* s = slotOf(slot);
    if (!s || !s->active) return "aus";
    if (leakTestActive(slot)) return "TEST-ALARM";
    if (s->alarm) return "LECK-ALARM";
    return s->wet ? "nass" : "trocken";
}

// ── NVS und Web ────────────────────────────────────────────────────────
// Platz 0: lkmode lksec lktid lkthr (wie bis 1.12), Platz 1: lk2mode ...
static const char* const LEAK_NVS_KEYS[2][4] = {
    {"lkmode",  "lksec",  "lktid",  "lkthr"},
    {"lk2mode", "lk2sec", "lk2tid", "lk2thr"}};

bool leakNvsHasSlot(Preferences& p, uint8_t slot) {
    return slot < LEAK_SLOTS && p.isKey(LEAK_NVS_KEYS[slot][0]);
}
void leakNvsLoad(Preferences& p, LeakConfig& c, uint8_t slot) {
    if (slot >= LEAK_SLOTS) return;
    const LeakConfig& d = slot ? LEAK_DEFAULT2 : LEAK_DEFAULT;
    const char* const* k = LEAK_NVS_KEYS[slot];
    c.mode     = p.getUChar(k[0], d.mode);
    c.alarmSec = p.getUChar(k[1], d.alarmSec);
    c.teleId   = p.getUChar(k[2], d.teleId);
    c.thr      = p.getUChar(k[3], d.thr);
    leakSanitize(c);
}
void leakNvsSave(Preferences& p, const LeakConfig& c, uint8_t slot) {
    if (slot >= LEAK_SLOTS) return;
    const char* const* k = LEAK_NVS_KEYS[slot];
    p.putUChar(k[0], c.mode);
    p.putUChar(k[1], c.alarmSec);
    p.putUChar(k[2], c.teleId);
    p.putUChar(k[3], c.thr);
}

static String leakKey(uint8_t slot, const char* name) {
    return String(slot ? "leak2_" : "leak_") + name;
}

String leakConfigJson(const LeakConfig& c, uint8_t slot) {
    return "\"" + leakKey(slot, "mode") + "\":" + String(c.mode) +
           ",\"" + leakKey(slot, "sec") + "\":" + String(c.alarmSec) +
           ",\"" + leakKey(slot, "tid") + "\":" + String(c.teleId) +
           ",\"" + leakKey(slot, "thr") + "\":" + String(c.thr);
}

bool leakConfigApply(const String& body, LeakConfig& c, uint8_t slot) {
    int v;
    bool changed = false;
    if (webJsonInt(body, leakKey(slot, "mode").c_str(), v) && v >= 0 && v < LEAK_MODE_COUNT && (uint8_t)v != c.mode) { c.mode = (uint8_t)v; changed = true; }
    if (webJsonInt(body, leakKey(slot, "sec").c_str(), v) && v >= 1 && v <= 30 && (uint8_t)v != c.alarmSec) { c.alarmSec = (uint8_t)v; changed = true; }
    if (webJsonInt(body, leakKey(slot, "tid").c_str(), v) && v >= 0 && v <= 31 && (uint8_t)v != c.teleId) { c.teleId = (uint8_t)v; changed = true; }
    if (webJsonInt(body, leakKey(slot, "thr").c_str(), v) && v >= 0 && v < LEAK_THR_COUNT && (uint8_t)v != c.thr) { c.thr = (uint8_t)v; changed = true; }
    if (webJsonInt(body, leakKey(slot, "test").c_str(), v)) leakTest(v ? 10000 : 0, slot);
    return changed;
}

String leakStatusJson(uint8_t slot) {
    LeakState* s = slotOf(slot);
    if (!s || !s->active) return "";
    String j = String(slot ? "\"leak2\"" : "\"leak\"") + ":{\"state\":\"" + String(leakStateText(slot)) + "\"";
    j += ",\"alarm\":" + String(leakAlarm(slot) ? "true" : "false");
    j += ",\"wet\":" + String(s->wet ? "true" : "false");
    j += ",\"mv\":" + String(s->mv);
    j += ",\"wet_count\":" + String(s->wetCnt);
    j += ",\"alarms\":" + String(s->alarms) + "}";
    return j;
}

#else
// Host (Tests, Pruefstand): kein Sensor
bool     leakIsActive(uint8_t)   { return false; }
bool     leakAnyActive()         { return false; }
bool     leakWet(uint8_t)        { return false; }
bool     leakAlarm(uint8_t)      { return false; }
bool     leakTestActive(uint8_t) { return false; }
int32_t  leakMilliVolts(uint8_t) { return -1; }
uint32_t leakAlarmCount(uint8_t) { return 0; }
uint8_t  leakWetCount(uint8_t)   { return 0; }
void     leakTest(uint32_t, uint8_t) {}
const char* leakStateText(uint8_t) { return "aus"; }
#endif
