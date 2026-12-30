/*
 * tests/test_wifi_jumper.cpp  -  RC_Common
 *
 * Unity-Tests fuer den WLAN-Jumper (WifiJumper in wifi_failsafe.h).
 */
#ifdef RC_COMMON_HOST_TEST
#include "unity.h"
#include "wifi_failsafe.h"

void setUp() {}
void tearDown() {}

static void test_start_ohne_ereignis() {
    WifiJumper j; j.begin(true, 0);
    TEST_ASSERT_TRUE(j.on());
    TEST_ASSERT_EQUAL(WJ_EV_NONE, j.update(true, 1000));
}
static void test_stecken_nach_500ms() {
    WifiJumper j; j.begin(false, 0);
    TEST_ASSERT_EQUAL(WJ_EV_NONE, j.update(true, 1000));
    TEST_ASSERT_EQUAL(WJ_EV_NONE, j.update(true, 1499));
    TEST_ASSERT_EQUAL(WJ_EV_ON,   j.update(true, 1500));
    TEST_ASSERT_EQUAL(WJ_EV_NONE, j.update(true, 3000));
    TEST_ASSERT_TRUE(j.on());
}
static void test_abziehen() {
    WifiJumper j; j.begin(true, 0);
    TEST_ASSERT_EQUAL(WJ_EV_NONE, j.update(false, 100));
    TEST_ASSERT_EQUAL(WJ_EV_OFF,  j.update(false, 600));
    TEST_ASSERT_FALSE(j.on());
}
static void test_wackeln_schaltet_nicht() {
    WifiJumper j; j.begin(false, 0);
    for (unsigned long t = 100; t < 3000; t += 200) TEST_ASSERT_EQUAL(WJ_EV_NONE, j.update(((t / 200) & 1) != 0, t));
    TEST_ASSERT_FALSE(j.on());
}
static void test_kurz_gesteckt_zaehlt_nicht() {
    WifiJumper j; j.begin(false, 0);
    j.update(true, 100);
    TEST_ASSERT_EQUAL(WJ_EV_NONE, j.update(false, 400));
    TEST_ASSERT_EQUAL(WJ_EV_NONE, j.update(false, 2000));
    TEST_ASSERT_FALSE(j.on());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_start_ohne_ereignis);
    RUN_TEST(test_stecken_nach_500ms);
    RUN_TEST(test_abziehen);
    RUN_TEST(test_wackeln_schaltet_nicht);
    RUN_TEST(test_kurz_gesteckt_zaehlt_nicht);
    return UNITY_END();
}

#endif
