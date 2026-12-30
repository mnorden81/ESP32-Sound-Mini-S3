/*
 * tests/test_restart.cpp  -  RC_Common
 *
 * Unity-Tests fuer den einheitlichen Neustart (rc_restart.h): Verzoegerung
 * fuer die Web-/Lua-Antwort, Ueberlauf von millis(), AP-Merker.
 */
#ifdef RC_COMMON_HOST_TEST

#include <unity.h>
#include "rc_restart.h"

void setUp() {}
void tearDown() {}

void test_timer_idle() {
    RcRestartTimer t;
    TEST_ASSERT_FALSE(t.pending());
    TEST_ASSERT_FALSE(t.due(0));
    TEST_ASSERT_FALSE(t.due(100000));
}

void test_timer_delay() {
    RcRestartTimer t;
    t.request(1000);
    TEST_ASSERT_TRUE(t.pending());
    TEST_ASSERT_FALSE(t.due(1000));
    TEST_ASSERT_FALSE(t.due(1499));
    TEST_ASSERT_TRUE(t.due(1500));
    TEST_ASSERT_TRUE(t.due(5000));
}

void test_timer_second_request_keeps_first() {
    RcRestartTimer t;
    t.request(1000);
    t.request(1400);          // z. B. Lua schickt den Wert doppelt
    TEST_ASSERT_TRUE(t.due(1500));
}

void test_timer_millis_overflow() {
    RcRestartTimer t;
    t.request(0xFFFFFF00UL);  // 256 ms vor dem Ueberlauf
    TEST_ASSERT_FALSE(t.due(0xFFFFFFF0UL));
    TEST_ASSERT_FALSE(t.due(0x00000010UL));
    TEST_ASSERT_TRUE(t.due(0x000000F4UL));
}

void test_keep_ap_mark() {
    TEST_ASSERT_TRUE(rcRestartKeepApFrom(true, RC_RESTART_AP_MARK));
    TEST_ASSERT_FALSE(rcRestartKeepApFrom(true, 0));
    TEST_ASSERT_FALSE(rcRestartKeepApFrom(false, RC_RESTART_AP_MARK));   // Strom aus, Absturz
    TEST_ASSERT_FALSE(rcRestartKeepApFrom(true, 0x12345678UL));          // Zufall im RTC-RAM
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_timer_idle);
    RUN_TEST(test_timer_delay);
    RUN_TEST(test_timer_second_request_keeps_first);
    RUN_TEST(test_timer_millis_overflow);
    RUN_TEST(test_keep_ap_mark);
    return UNITY_END();
}

#endif
