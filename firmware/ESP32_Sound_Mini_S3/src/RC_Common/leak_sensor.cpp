// leak_sensor.cpp - RC_Common, siehe leak_sensor.h
#include "leak_sensor.h"
#include "lua_menu.h"

void leakSanitize(LeakConfig& c) {
    if (c.mode > 1) c.mode = 0;
    if (c.alarmSec < 1 || c.alarmSec > 30) c.alarmSec = LEAK_DEFAULT.alarmSec;
    if (c.teleId > 31) c.teleId = LEAK_DEFAULT.teleId;
    if (c.thr >= LEAK_THR_COUNT) c.thr = LEAK_DEFAULT.thr;
}

// ── Lua ────────────────────────────────────────────────────────────────
static const LeakLuaHooks* s_lua = nullptr;

// arg: 0 Versorgung, 1 Alarm nach, 2 Telemetrie ID, 3 testen, 4 Schwelle
static uint8_t luaLeakGet(uint8_t i) {
    if (!s_lua || !s_lua->cfg) return 0;
    const LeakConfig& c = *s_lua->cfg;
    switch (i) {
        case 0: return c.mode;
        case 1: return c.alarmSec;
        case 2: return c.teleId;
        case 3: return leakTestActive() ? 1 : 0;
        default: return c.thr;
    }
}
static void luaLeakSet(uint8_t i, uint8_t v) {
    if (i == 3) { leakTest(v ? 10000 : 0); return; }
    if (!s_lua || !s_lua->cfg) return;
    LeakConfig& c = *s_lua->cfg;
    if (i == 0) c.mode = v; else if (i == 1) c.alarmSec = v; else if (i == 2) c.teleId = v; else c.thr = v;
    leakSanitize(c);
    if (s_lua->save) s_lua->save();
}
static void luaLeakView(uint8_t, LuaView& v, char*) {
    if (!s_lua || !s_lua->selected || !s_lua->selected()) v.hidden = true;
}
static void luaLeakViewState(uint8_t a, LuaView& v, char* buf) {
    luaLeakView(a, v, buf);
    v.text = leakIsActive() ? leakStateText() : "nach Neustart aktiv";
}

void leakLuaAdd(LuaMenu& m, uint8_t id, uint8_t parent, const LeakLuaHooks* hooks) {
    s_lua = hooks;
    m.select(id,     parent, "Leck Versorgung", LEAK_MODE_OPTIONS, luaLeakGet, luaLeakSet, 0)->view = luaLeakView;
    m.u8(id + 1,     parent, "Leck Alarm nach", 1, 30, "s", luaLeakGet, luaLeakSet, 1)->view = luaLeakView;
    m.u8(id + 2,     parent, "Leck Telemetrie ID", 0, 31, "", luaLeakGet, luaLeakSet, 2)->view = luaLeakView;
    m.info(id + 3,   parent, "Leck Status", "")->view = luaLeakViewState;
    m.select(id + 4, parent, "Leck testen", "Aus;10 s", luaLeakGet, luaLeakSet, 3)->view = luaLeakView;
    m.select(id + 5, parent, "Leck Schwelle", LEAK_THR_OPTIONS, luaLeakGet, luaLeakSet, 4)->view = luaLeakView;
}

#ifdef ARDUINO
#include "CRSF_ESP32/crsf_esp32.h"
#include "web_common.h"

static const LeakConfig* s_cfg = &LEAK_DEFAULT;
static bool     s_active = false;
static uint8_t  s_rx = 0, s_tx = 0;
static bool     s_charging = false;
static unsigned long s_start = 0;
static bool     s_wet = false, s_alarm = false;
static uint8_t  s_wetCnt = 0, s_dryCnt = 0;
static int32_t  s_mv = -1;
static uint32_t s_alarms = 0;
static unsigned long s_testUntil = 0;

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

void leakUseConfig(const LeakConfig* cfg) { s_cfg = cfg ? cfg : &LEAK_DEFAULT; }

void leakInit(uint8_t rx, uint8_t tx) {
    s_rx = rx; s_tx = tx; s_active = true;
    pinMode(s_tx, OUTPUT); digitalWrite(s_tx, LOW);
    pinMode(s_rx, OUTPUT); digitalWrite(s_rx, LOW);
    s_start = millis();
}

void leakUpdate() {
    if (!s_active) return;
    unsigned long now = millis();
    if (!s_charging) {
        if (now - s_start < LEAK_INTERVAL_MS) return;
        s_start = now;
        s_charging = true;
        if (s_cfg->mode == 1) {           // TX als VCC
            pinMode(s_rx, INPUT);
            digitalWrite(s_tx, HIGH);
        } else {                          // ohne VCC: interner Pull-up
            digitalWrite(s_tx, LOW);
            pinMode(s_rx, INPUT_PULLUP);
        }
        return;
    }
    if (now - s_start < (s_cfg->mode == 1 ? 250UL : 50UL)) return;
    s_charging = false;
    bool low = digitalRead(s_rx) == LOW;
    s_mv = isAdc1(s_rx) ? (int32_t)analogReadMilliVolts(s_rx) : -1;
    int32_t thrMv = leakThrMilliVolts(s_cfg->thr);   // Spannungsschwelle
    s_wet = (s_mv >= 0 && thrMv > 0) ? (s_mv < thrMv) : low;
    digitalWrite(s_tx, LOW);
    pinMode(s_rx, OUTPUT);
    digitalWrite(s_rx, LOW);              // Fuehler spannungslos

    if (s_wet) { s_dryCnt = 0; if (s_wetCnt < 255) s_wetCnt++; }
    else       { s_wetCnt = 0; if (s_dryCnt < 255) s_dryCnt++; }
    if (!s_alarm && s_wetCnt >= s_cfg->alarmSec) {
        s_alarm = true; s_alarms++;
        Serial.println("LECK-ALARM: Wasser am Fuehler");
    } else if (s_alarm && s_dryCnt >= s_cfg->alarmSec) {
        s_alarm = false;
        Serial.println("Leck-Alarm vorbei");
    }
}

bool leakTestActive() { return s_testUntil && (long)(s_testUntil - millis()) > 0; }
void leakTest(uint32_t ms) { s_testUntil = ms ? millis() + ms : 0; }

void leakTelemetry(CRSF& crsf) {
    static unsigned long last = 0;
    if (!s_active) return;
    unsigned long now = millis();
    if (now - last < 1000) return;
    last = now;
    crsf.send_tele_Temp(s_cfg->teleId, {leakAlarm() ? 1000 : 0, s_wet ? 1000 : 0});
}

bool     leakIsActive()   { return s_active; }
bool     leakWet()        { return s_wet; }
bool     leakAlarm()      { return s_alarm || leakTestActive(); }
int32_t  leakMilliVolts() { return s_mv; }
uint32_t leakAlarmCount() { return s_alarms; }
uint8_t  leakWetCount()   { return s_wetCnt; }
const char* leakStateText() {
    if (!s_active) return "aus";
    if (leakTestActive()) return "TEST-ALARM";
    if (s_alarm) return "LECK-ALARM";
    return s_wet ? "nass" : "trocken";
}

// ── NVS und Web ────────────────────────────────────────────────────────
void leakNvsLoad(Preferences& p, LeakConfig& c) {
    c.mode     = p.getUChar("lkmode", LEAK_DEFAULT.mode);
    c.alarmSec = p.getUChar("lksec",  LEAK_DEFAULT.alarmSec);
    c.teleId   = p.getUChar("lktid",  LEAK_DEFAULT.teleId);
    c.thr      = p.getUChar("lkthr",  LEAK_DEFAULT.thr);
    leakSanitize(c);
}
void leakNvsSave(Preferences& p, const LeakConfig& c) {
    p.putUChar("lkmode", c.mode);
    p.putUChar("lksec",  c.alarmSec);
    p.putUChar("lktid",  c.teleId);
    p.putUChar("lkthr",  c.thr);
}

String leakConfigJson(const LeakConfig& c) {
    return "\"leak_mode\":" + String(c.mode) + ",\"leak_sec\":" + String(c.alarmSec) +
           ",\"leak_tid\":" + String(c.teleId) + ",\"leak_thr\":" + String(c.thr);
}

bool leakConfigApply(const String& body, LeakConfig& c) {
    int v;
    bool changed = false;
    if (webJsonInt(body, "leak_mode", v) && v >= 0 && v <= 1 && (uint8_t)v != c.mode) { c.mode = (uint8_t)v; changed = true; }
    if (webJsonInt(body, "leak_sec", v) && v >= 1 && v <= 30 && (uint8_t)v != c.alarmSec) { c.alarmSec = (uint8_t)v; changed = true; }
    if (webJsonInt(body, "leak_tid", v) && v >= 0 && v <= 31 && (uint8_t)v != c.teleId) { c.teleId = (uint8_t)v; changed = true; }
    if (webJsonInt(body, "leak_thr", v) && v >= 0 && v < LEAK_THR_COUNT && (uint8_t)v != c.thr) { c.thr = (uint8_t)v; changed = true; }
    if (webJsonInt(body, "leak_test", v)) leakTest(v ? 10000 : 0);
    return changed;
}

String leakStatusJson() {
    if (!s_active) return "";
    String j = "\"leak\":{\"state\":\"" + String(leakStateText()) + "\"";
    j += ",\"alarm\":" + String(leakAlarm() ? "true" : "false");
    j += ",\"wet\":" + String(s_wet ? "true" : "false");
    j += ",\"mv\":" + String(s_mv);
    j += ",\"wet_count\":" + String(s_wetCnt);
    j += ",\"alarms\":" + String(s_alarms) + "}";
    return j;
}

#else
// Host (Tests, Pruefstand): kein Sensor
bool     leakIsActive()   { return false; }
bool     leakWet()        { return false; }
bool     leakAlarm()      { return false; }
bool     leakTestActive() { return false; }
int32_t  leakMilliVolts() { return -1; }
uint32_t leakAlarmCount() { return 0; }
uint8_t  leakWetCount()   { return 0; }
void     leakTest(uint32_t) {}
const char* leakStateText() { return "aus"; }
#endif
