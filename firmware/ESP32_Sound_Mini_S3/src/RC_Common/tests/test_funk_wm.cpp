/*
 * tests/test_funk_wm.cpp  -  RC_Common 1.11.1
 *
 * Unity-Tests fuer funk_wm.h (ohne ESP32): Teilnehmer am ESP-NOW-Master
 * von Wilhelm Meier (Protokoll v5 und v6). Die Pakete werden hier so gebaut wie
 * in seinem EspNowProtocol.cpp (writeMasterHeader + packChannels).
 * Start mit:  sh RC_Common/tests/run_tests.sh
 */
#ifdef RC_COMMON_HOST_TEST

#include <unity.h>
#include <vector>
#include <string.h>
#include "funk_wm.h"

void setUp() {}
void tearDown() {}

static const uint8_t UID[6]    = {0x8f, 0x34, 0xb8, 0x30, 0x45, 0x7a};
static const uint8_t OWN[6]    = {0x34, 0x85, 0x18, 0x01, 0x02, 0x03};
static const uint8_t MASTER[6] = {0x24, 0x0a, 0xc4, 0x11, 0x22, 0x33};
static const uint8_t OTHER[6]  = {0x24, 0x0a, 0xc4, 0x44, 0x55, 0x66};

static void put32(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; i++) v.push_back((uint8_t)(x >> (8 * i))); }

static uint8_t g_ver = 5;   // Protokoll der gebauten Pakete

static std::vector<uint8_t> header(uint8_t kind, uint32_t session, uint16_t seq, bool valid) {
    std::vector<uint8_t> v = {'E', 'N', g_ver, kind};
    v.insert(v.end(), UID, UID + 6);
    put32(v, session);
    v.push_back((uint8_t)seq); v.push_back((uint8_t)(seq >> 8));
    v.push_back(valid ? 1 : 0);
    return v;
}

static void fixCrc(std::vector<uint8_t>& f) { f.back() = wmCrc8(f.data() + 2, f.size() - 3); }

// Kanal-Frame wie Wilhelms packChannels(): 22 Byte Kanaele + Status-Byte
static std::vector<uint8_t> rcFrame(uint16_t ch0) {
    std::vector<uint8_t> f = {0xC8, 25, 0x16};
    uint32_t acc = 0; int bits = 0;
    for (int i = 0; i < 16; i++) {
        acc |= (uint32_t)((i == 0 ? ch0 : 992) & 0x7FF) << bits;
        bits += 11;
        while (bits >= 8) { f.push_back((uint8_t)acc); acc >>= 8; bits -= 8; }
    }
    f.push_back(0x00);   // Status (nicht scharf)
    f.push_back(0);
    fixCrc(f);
    return f;
}

static std::vector<uint8_t> extFrame(uint8_t type, uint8_t dst, uint8_t src, uint8_t extra) {
    std::vector<uint8_t> f = {0xC8, 0, type, dst, src};
    for (uint8_t i = 0; i < extra; i++) f.push_back(i);
    f.push_back(0);
    f[1] = (uint8_t)(f.size() - 2);
    fixCrc(f);
    return f;
}

static std::vector<uint8_t> cycle(uint32_t session, uint16_t seq, uint8_t slot, uint16_t mask,
                                  std::vector<std::vector<uint8_t>> extra = {}) {
    auto v = header(1, session, seq, mask != 0);
    v.push_back(slot); v.push_back((uint8_t)mask); v.push_back((uint8_t)(mask >> 8));
    auto rc = rcFrame(1500);
    v.insert(v.end(), rc.begin(), rc.end());
    for (auto& f : extra) v.insert(v.end(), f.begin(), f.end());
    return v;
}

static void test_md5_and_uid() {
    uint8_t md[16];
    wmMd5((const uint8_t*)"", 0, md);
    TEST_ASSERT_EQUAL_HEX8(0xd4, md[0]); TEST_ASSERT_EQUAL_HEX8(0x1d, md[1]); TEST_ASSERT_EQUAL_HEX8(0x7e, md[15]);
    std::vector<uint8_t> a(100, 'a');
    wmMd5(a.data(), a.size(), md);   // ueber einen 64-Byte-Block hinaus
    TEST_ASSERT_EQUAL_HEX8(0x36, md[0]); TEST_ASSERT_EQUAL_HEX8(0xdf, md[15]);
    uint8_t uid[6];
    wmUidFromPhrase("Meine Bindphrase", uid);   // Python: md5(b'-DMY_BINDING_PHRASE="Meine Bindphrase"')
    TEST_ASSERT_EQUAL_HEX8_ARRAY(UID, uid, 6);
}

static void test_decode_rejects() {
    WmPoll p;
    auto c = cycle(7, 1, 0, 0xFFFF);
    TEST_ASSERT_TRUE(wmDecodePoll(MASTER, c.data(), c.size(), UID, OWN, p));
    TEST_ASSERT_EQUAL_UINT8(WM_KIND_CYCLE, p.kind);
    TEST_ASSERT_EQUAL_UINT8(0, p.slot);
    TEST_ASSERT_TRUE(p.valid);
    auto bad = c; bad[2] = 4;                  // andere Protokollversion
    TEST_ASSERT_FALSE(wmDecodePoll(MASTER, bad.data(), bad.size(), UID, OWN, p));
    bad = c; bad[5] ^= 1;                      // andere Bindephrase
    TEST_ASSERT_FALSE(wmDecodePoll(MASTER, bad.data(), bad.size(), UID, OWN, p));
    bad = c; bad.back() ^= 1;                  // CRC eines Frames kaputt
    TEST_ASSERT_FALSE(wmDecodePoll(MASTER, bad.data(), bad.size(), UID, OWN, p));
    auto inv = cycle(7, 1, 0, 0); inv[16] = 1; // gueltig-Flag passt nicht zur Maske
    TEST_ASSERT_FALSE(wmDecodePoll(MASTER, inv.data(), inv.size(), UID, OWN, p));
    TEST_ASSERT_FALSE(wmDecodePoll(OWN, c.data(), c.size(), UID, OWN, p));   // eigenes Echo
    auto disc = header(4, 7, 2, false);
    TEST_ASSERT_TRUE(wmDecodePoll(MASTER, disc.data(), disc.size(), UID, OWN, p));
    TEST_ASSERT_EQUAL_UINT8(WM_NO_SLOT, p.slot);
    auto reply = header(2, 7, 2, true);        // Antwort eines anderen Slaves
    reply.insert(reply.end(), MASTER, MASTER + 6); reply.push_back(1);
    TEST_ASSERT_FALSE(wmDecodePoll(OTHER, reply.data(), reply.size(), UID, OWN, p));
}

static void test_join_then_cycle() {
    WmSlave s;
    s.reset(UID, OWN, 12345);
    WmPoll p;
    uint32_t t = 1000000;
    // Suchen, bis sich der Slave anmeldet (Zufall etwa 1/4)
    int joins = 0;
    for (uint16_t seq = 1; seq < 60 && !joins; seq++) {
        auto d = header(4, 99, seq, false);
        t += 10000;
        TEST_ASSERT_TRUE(s.accept(MASTER, d.data(), d.size(), t, p) > 0);
        if (s.replyDue) {
            TEST_ASSERT_TRUE(s.waitUs(t) >= 200 && s.waitUs(t) <= 400);
            TEST_ASSERT_EQUAL_INT(0, s.replyState(t));
            uint32_t at = t + s.waitUs(t);
            TEST_ASSERT_EQUAL_INT(1, s.replyState(at));
            uint8_t h[WM_REPLY_HEADER];
            TEST_ASSERT_EQUAL_UINT32(WM_REPLY_HEADER, s.header(h));
            TEST_ASSERT_EQUAL_UINT8(WM_KIND_JOIN, h[3]);
            TEST_ASSERT_EQUAL_HEX8_ARRAY(MASTER, h + WM_HEADER, 6);
            TEST_ASSERT_EQUAL_HEX8(WM_NO_SLOT, h[WM_HEADER + 6]);
            TEST_ASSERT_EQUAL_UINT16(seq, wmRead16(h + 14));   // Master prueft die Folgenummer
            joins++;
        }
    }
    TEST_ASSERT_EQUAL_INT(1, joins);
    // Master vergibt Platz 2 und fragt ab
    auto c = cycle(99, 200, 2, 0xFFFF, {extFrame(0x28, 0x00, 0xEA, 2)});
    t += 10000;
    TEST_ASSERT_EQUAL_INT(2, s.accept(MASTER, c.data(), c.size(), t, p));
    TEST_ASSERT_EQUAL_UINT8(2, s.slot);
    TEST_ASSERT_TRUE(s.connected(t));
    TEST_ASSERT_EQUAL_UINT32(200, s.waitUs(t));
    TEST_ASSERT_EQUAL_INT(1, s.replyState(t + 250));
    uint8_t h[WM_REPLY_HEADER];
    s.header(h);
    TEST_ASSERT_EQUAL_UINT8(WM_KIND_REPLY, h[3]);
    TEST_ASSERT_EQUAL_UINT8(2, h[WM_HEADER + 6]);
    TEST_ASSERT_EQUAL_UINT8(1, h[16]);
    // Gleiche Folgenummer nochmal = doppelt, wird verworfen
    TEST_ASSERT_EQUAL_INT(0, s.accept(MASTER, c.data(), c.size(), t + 100, p));
    // Fremder Master waehrend der Verbindung wird ignoriert
    auto f = cycle(5, 1, 0, 0xFFFF);
    TEST_ASSERT_EQUAL_INT(0, s.accept(OTHER, f.data(), f.size(), t + 200, p));
    // Suche vom eigenen Master: Platz bleibt, keine Anmeldung
    auto d = header(4, 99, 201, true);
    TEST_ASSERT_EQUAL_INT(1, s.accept(MASTER, d.data(), d.size(), t + 2000, p));
    TEST_ASSERT_EQUAL_UINT8(2, s.slot);
    TEST_ASSERT_FALSE(s.replyDue);
}

static void test_window_and_timeout() {
    WmSlave s;
    s.reset(UID, OWN, 1);
    WmPoll p;
    auto c = cycle(3, 10, 0, 0xFFFF);
    uint32_t t = 5000;
    TEST_ASSERT_EQUAL_INT(2, s.accept(MASTER, c.data(), c.size(), t, p));
    TEST_ASSERT_EQUAL_INT(-1, s.replyState(t + 200 + WM_SEND_WINDOW_US + 1));   // zu spaet
    TEST_ASSERT_TRUE(s.connected(t + 99000));
    TEST_ASSERT_FALSE(s.connected(t + 100000));
    TEST_ASSERT_TRUE(s.expire(t + 100000));     // Platz verloren
    TEST_ASSERT_EQUAL_UINT8(WM_NO_SLOT, s.slot);
    // Master ohne gueltige Kanaele (ELRS-Link weg): verbunden, aber valid=false
    auto c2 = cycle(3, 11, 0, 0);
    TEST_ASSERT_TRUE(s.accept(MASTER, c2.data(), c2.size(), t + 150000, p) > 0);
    TEST_ASSERT_FALSE(s.valid);
}

static void test_frames() {
    auto rc = rcFrame(1700);
    TEST_ASSERT_EQUAL_UINT32(27, rc.size());
    uint8_t out[26];
    TEST_ASSERT_EQUAL_UINT8(26, wmPlainRcFrame(rc.data(), (uint8_t)rc.size(), out));
    TEST_ASSERT_TRUE(wmValidFrame(out, 26));
    TEST_ASSERT_EQUAL_MEMORY(rc.data() + 3, out + 3, 22);
    auto lua = extFrame(0x2C, 0xC2, 0xEA, 2);
    TEST_ASSERT_TRUE(wmForUs(lua.data(), (uint8_t)lua.size()));
    auto toRx = extFrame(0x2C, 0xEC, 0xEA, 2);
    TEST_ASSERT_FALSE(wmForUs(toRx.data(), (uint8_t)toRx.size()));
    auto toAlias = extFrame(0x2C, 0xD1, 0xEA, 2);
    TEST_ASSERT_FALSE(wmForUs(toAlias.data(), (uint8_t)toAlias.size()));
    auto ping = extFrame(0x28, 0x00, 0xEA, 0);
    TEST_ASSERT_TRUE(wmForUs(ping.data(), (uint8_t)ping.size()));
    TEST_ASSERT_FALSE(wmUplinkAllowed(rc.data(), (uint8_t)rc.size()));
    TEST_ASSERT_TRUE(wmUplinkAllowed(lua.data(), (uint8_t)lua.size()));
}

// Verlust aus Folgenummern: 1 Slave -> Schritt 2 (Abfrage + Suche)
static void test_poll_loss() {
    WmSlave s;
    uint16_t q = 100;
    for (int i = 0; i < 50; i++) { s.notePoll(q); q += 2; }
    TEST_ASSERT_EQUAL_UINT32(0, s.pollsMissed);
    q += 2; s.notePoll(q);                      // eine Abfrage verpasst
    TEST_ASSERT_EQUAL_UINT32(1, s.pollsMissed);
    q += 6; s.notePoll(q);                      // drei verpasst
    TEST_ASSERT_EQUAL_UINT32(3 + 1 - 1, s.pollsMissed - 0);
    // zweiter Slave kommt dazu: Schritt 3, nach zwei Fenstern kein Verlust mehr
    for (int i = 0; i < 140; i++) { q += 3; s.notePoll(q); }
    uint32_t m = s.pollsMissed;
    for (int i = 0; i < 50; i++) { q += 3; s.notePoll(q); }
    TEST_ASSERT_EQUAL_UINT32(m, s.pollsMissed);
    TEST_ASSERT_EQUAL_UINT16(3, s.pollStep());
    // Slave geht: Schritt 2 sofort ohne Verlust
    for (int i = 0; i < 10; i++) { q += 2; s.notePoll(q); }
    TEST_ASSERT_EQUAL_UINT32(m, s.pollsMissed);
}

// 1.11.1: Protokoll v6 (Wilhelm ab 2026-12-25)
static void test_v6() {
    g_ver = 6;
    WmSlave s;
    s.reset(UID, OWN, 777);
    WmPoll p;
    uint32_t t = 2000000;
    // Suche "nur Steuer-Slaves" (Flag 0x08) wird ignoriert, nie Anmeldung
    for (uint16_t seq = 1; seq < 40; seq++) {
        auto d = header(4, 42, seq, false);
        d[16] = WM_FLAG_CTRL_FREE | WM_FLAG_CTRL_ONLY;
        t += 10000;
        TEST_ASSERT_EQUAL_INT(0, s.accept(MASTER, d.data(), d.size(), t, p));
    }
    TEST_ASSERT_FALSE(s.masterSeen);
    // Reservierte Bits und Rollen-Bit vom Master: verworfen
    auto bad = header(4, 42, 50, false); bad[16] = 0x10;
    TEST_ASSERT_FALSE(wmDecodePoll(MASTER, bad.data(), bad.size(), UID, OWN, p));
    bad[16] = WM_FLAG_CONTROL;
    TEST_ASSERT_FALSE(wmDecodePoll(MASTER, bad.data(), bad.size(), UID, OWN, p));
    // Abfrage mit Such-Flag: verworfen
    auto cb = cycle(42, 51, 0, 0xFFFF); cb[16] |= WM_FLAG_CTRL_FREE;
    TEST_ASSERT_FALSE(wmDecodePoll(MASTER, cb.data(), cb.size(), UID, OWN, p));
    // Abfrage an den Steuer-Platz 3: nicht fuer uns
    auto c3 = cycle(42, 52, 3, 0xFFFF);
    TEST_ASSERT_FALSE(wmDecodePoll(MASTER, c3.data(), c3.size(), UID, OWN, p));
    // Normale Suche mit "Steuer-Platz frei" (0x04): Anmeldung in v6
    int joins = 0;
    for (uint16_t seq = 60; seq < 120 && !joins; seq++) {
        auto d = header(4, 42, seq, false);
        d[16] = WM_FLAG_CTRL_FREE;
        t += 10000;
        TEST_ASSERT_TRUE(s.accept(MASTER, d.data(), d.size(), t, p) > 0);
        TEST_ASSERT_EQUAL_UINT8(6, p.version);
        if (s.replyDue) {
            uint8_t h[WM_REPLY_HEADER];
            s.header(h);
            TEST_ASSERT_EQUAL_UINT8(6, h[2]);
            TEST_ASSERT_EQUAL_UINT8(WM_KIND_JOIN, h[3]);
            TEST_ASSERT_EQUAL_HEX8(0, h[16] & WM_FLAG_CONTROL);   // Rolle Empfaenger
            joins++;
            s.replyDue = false;
        }
    }
    TEST_ASSERT_EQUAL_INT(1, joins);
    auto c = cycle(42, 300, 1, 0xFFFF);
    t += 10000;
    TEST_ASSERT_EQUAL_INT(2, s.accept(MASTER, c.data(), c.size(), t, p));
    TEST_ASSERT_TRUE(s.connected(t));
    uint8_t h[WM_REPLY_HEADER];
    s.header(h);
    TEST_ASSERT_EQUAL_UINT8(6, h[2]);
    TEST_ASSERT_EQUAL_UINT8(WM_KIND_REPLY, h[3]);
    TEST_ASSERT_EQUAL_UINT8(1, h[WM_HEADER + 6]);
    TEST_ASSERT_EQUAL_HEX8(WM_FLAG_VALID, h[16]);
    // Unbekannte Version 7: verworfen
    g_ver = 7;
    auto v7 = cycle(42, 301, 1, 0xFFFF);
    TEST_ASSERT_FALSE(wmDecodePoll(MASTER, v7.data(), v7.size(), UID, OWN, p));
    // v5 bleibt verstanden, Antwort dann wieder in v5
    g_ver = 5;
    WmSlave s5;
    s5.reset(UID, OWN, 1);
    auto c5 = cycle(9, 10, 0, 0xFFFF);
    TEST_ASSERT_EQUAL_INT(2, s5.accept(MASTER, c5.data(), c5.size(), 5000000, p));
    s5.header(h);
    TEST_ASSERT_EQUAL_UINT8(5, h[2]);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_md5_and_uid);
    RUN_TEST(test_decode_rejects);
    RUN_TEST(test_join_then_cycle);
    RUN_TEST(test_window_and_timeout);
    RUN_TEST(test_frames);
    RUN_TEST(test_poll_loss);
    RUN_TEST(test_v6);
    return UNITY_END();
}

#endif
