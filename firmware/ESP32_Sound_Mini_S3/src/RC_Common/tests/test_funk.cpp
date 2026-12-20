/*
 * tests/test_funk.cpp  -  RC_Common 1.10.0
 *
 * Unity-Tests fuer funk_bundle.h (ohne ESP32):
 * Buendel (mehrere CRSF-Frames je Funkpaket) und ELRS-Link-Status aus der
 * Link-Statistik. Start mit:  sh RC_Common/tests/run_tests.sh
 */
#ifdef RC_COMMON_HOST_TEST

#include <unity.h>
#include <vector>
#include <string.h>
#include "funk_bundle.h"

void setUp() {}
void tearDown() {}

// CRSF-Frame mit Typ t und n Nutzbytes (CRC egal fuer diese Tests)
static std::vector<uint8_t> frame(uint8_t t, uint8_t n, uint8_t fill = 0) {
    std::vector<uint8_t> f;
    f.push_back(0xC8); f.push_back(n + 2); f.push_back(t);
    for (uint8_t i = 0; i < n; i++) f.push_back(fill + i);
    f.push_back(0x55);
    return f;
}

static void test_bundle_add_and_split() {
    FunkBundle b;
    TEST_ASSERT_TRUE(b.empty());
    auto a = frame(0x2B, 10, 1), c = frame(0x14, 10, 2);
    TEST_ASSERT_TRUE(b.add(a.data(), a.size(), 100));
    TEST_ASSERT_TRUE(b.add(c.data(), c.size(), 101));
    TEST_ASSERT_EQUAL(1 + a.size() + c.size(), b.len);
    TEST_ASSERT_EQUAL(100, b.firstMs);
    std::vector<std::vector<uint8_t>> out;
    int n = funkBundleEach(b.buf, b.len, [&](const uint8_t* f, uint8_t l) { out.emplace_back(f, f + l); });
    TEST_ASSERT_EQUAL(2, n);
    TEST_ASSERT_TRUE(out[0] == a);
    TEST_ASSERT_TRUE(out[1] == c);
}

static void test_bundle_due() {
    FunkBundle b;
    auto t = frame(0x2B, 8);
    b.add(t.data(), t.size(), 1000);
    TEST_ASSERT_FALSE(b.due(1000 + FUNK_BUNDLE_WAIT_MS - 1));
    TEST_ASSERT_TRUE(b.due(1000 + FUNK_BUNDLE_WAIT_MS));
    auto rc = frame(0x16, 22);
    b.add(rc.data(), rc.size(), 1001);
    TEST_ASSERT_TRUE(b.hasRc);
    TEST_ASSERT_TRUE(b.due(1001));          // Kanaele sofort
    b.clear();
    TEST_ASSERT_FALSE(b.due(5000));
}

static void test_bundle_full() {
    FunkBundle b;
    auto f = frame(0x2B, 60);                // 64 Byte
    TEST_ASSERT_TRUE(b.add(f.data(), f.size(), 0));
    TEST_ASSERT_TRUE(b.add(f.data(), f.size(), 0));
    TEST_ASSERT_TRUE(b.add(f.data(), f.size(), 0));   // 1 + 192 = 193
    TEST_ASSERT_FALSE(b.fits(f.size()));
    TEST_ASSERT_FALSE(b.add(f.data(), f.size(), 0));
    TEST_ASSERT_EQUAL(193, b.len);
}

static void test_bundle_broken() {
    uint8_t body[] = {0, 0xC8, 12, 0x2B, 1, 2};       // Laenge zeigt ueber das Ende
    int calls = 0;
    TEST_ASSERT_EQUAL(-1, funkBundleEach(body, sizeof(body), [&](const uint8_t*, uint8_t) { calls++; }));
    TEST_ASSERT_EQUAL(0, calls);
    uint8_t onlyFlags[] = {3};
    TEST_ASSERT_EQUAL(0, funkBundleEach(onlyFlags, 1, [&](const uint8_t*, uint8_t) { calls++; }));
    TEST_ASSERT_EQUAL(-1, funkBundleEach(onlyFlags, 0, [&](const uint8_t*, uint8_t) { calls++; }));
}

static void test_elrs_state() {
    FunkElrsState s;
    TEST_ASSERT_EQUAL(0, s.flags(0));                         // nie 0x14 gesehen
    TEST_ASSERT_EQUAL(0, funkElrsCode(s.flags(0)));
    auto ls = frame(0x14, 10);                                 // 14 Byte
    ls[5] = 100;                                               // Uplink-LQ
    s.onFrame(ls.data(), ls.size(), 1000);
    TEST_ASSERT_EQUAL(1, funkElrsCode(s.flags(1500)));
    TEST_ASSERT_EQUAL(2, funkElrsCode(s.flags(1000 + FUNK_ELRS_TIMEOUT_MS + 1)));
    ls[5] = 0;                                                 // LQ 0 = weg
    s.onFrame(ls.data(), ls.size(), 3000);
    TEST_ASSERT_EQUAL(2, funkElrsCode(s.flags(3000)));
    auto shortLs = frame(0x14, 4);                             // zu kurz: ignoriert
    shortLs[5] = 99;
    s.onFrame(shortLs.data(), shortLs.size(), 3100);
    TEST_ASSERT_EQUAL(3000, s.lastMs);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_bundle_add_and_split);
    RUN_TEST(test_bundle_due);
    RUN_TEST(test_bundle_full);
    RUN_TEST(test_bundle_broken);
    RUN_TEST(test_elrs_state);
    return UNITY_END();
}

#endif
