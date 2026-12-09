/*
 * tests/test_factory.cpp  -  RC_Common
 *
 * Unity-Tests fuer die Werkseinstellung (factory_reset.h): BOOT-Taste mit
 * Loslass-Zeiten und LED-Farben, Lua-Bestaetigung in zwei Stufen.
 */
#ifdef RC_COMMON_HOST_TEST

#include <unity.h>
#include "factory_reset.h"
#include "lua_menu.h"

void setUp() {}
void tearDown() {}

// Taste ab t0 fuer ms halten, Ereignis beim Loslassen
static uint8_t hold(FactoryButton& b, unsigned long t0, unsigned long ms) {
    b.update(true, t0);
    for (unsigned long t = t0; t < t0 + ms; t += 100) b.update(true, t);
    return b.update(false, t0 + ms);
}

void test_button_needs_release_first() {
    FactoryButton b;
    // beim Start gehalten (BOOT-Fenster): zaehlt nicht
    TEST_ASSERT_EQUAL_UINT8(FBTN_EV_NONE, b.update(true, 0));
    TEST_ASSERT_EQUAL_UINT8(FBTN_EV_NONE, b.update(true, 12000));
    TEST_ASSERT_EQUAL_UINT8(FBTN_EV_NONE, b.update(false, 12100));
    TEST_ASSERT_EQUAL_UINT8(FBTN_IDLE, b.phase(12100));
    // danach normal
    TEST_ASSERT_EQUAL_UINT8(FBTN_EV_RESET, hold(b, 20000, 11000));
}

void test_button_release_windows() {
    FactoryButton b; b.update(false, 0);
    TEST_ASSERT_EQUAL_UINT8(FBTN_EV_NONE,  hold(b, 1000, 500));
    TEST_ASSERT_EQUAL_UINT8(FBTN_EV_NONE,  hold(b, 3000, 1999));
    TEST_ASSERT_EQUAL_UINT8(FBTN_EV_WIFI,  hold(b, 10000, 2000));
    TEST_ASSERT_EQUAL_UINT8(FBTN_EV_WIFI,  hold(b, 20000, 4999));
    TEST_ASSERT_EQUAL_UINT8(FBTN_EV_NONE,  hold(b, 30000, 5000));
    TEST_ASSERT_EQUAL_UINT8(FBTN_EV_NONE,  hold(b, 40000, 9999));
    TEST_ASSERT_EQUAL_UINT8(FBTN_EV_RESET, hold(b, 60000, 10000));
    TEST_ASSERT_EQUAL_UINT8(FBTN_EV_RESET, hold(b, 80000, 14999));
    TEST_ASSERT_EQUAL_UINT8(FBTN_EV_NONE,  hold(b, 100000, 15000));
    TEST_ASSERT_EQUAL_UINT8(FBTN_EV_NONE,  hold(b, 130000, 60000));
}

void test_button_phases_and_led() {
    FactoryButton b; b.update(false, 0);
    b.update(true, 1000);
    TEST_ASSERT_TRUE(b.pressed());
    TEST_ASSERT_EQUAL_UINT8(FBTN_SHORT,    b.phase(2000));
    TEST_ASSERT_EQUAL_UINT8(FBTN_WIFI,     b.phase(3000));
    TEST_ASSERT_EQUAL_UINT8(FBTN_WAIT,     b.phase(6000));
    TEST_ASSERT_EQUAL_UINT8(FBTN_ARMED,    b.phase(11000));
    TEST_ASSERT_EQUAL_UINT8(FBTN_TOO_LONG, b.phase(16000));
    uint8_t r, g, bl;
    TEST_ASSERT_FALSE(factoryButtonLook(FBTN_SHORT, 0, true, r, g, bl));
    TEST_ASSERT_TRUE(factoryButtonLook(FBTN_WIFI, 0, true, r, g, bl));
    TEST_ASSERT_EQUAL_UINT8(40, bl); TEST_ASSERT_EQUAL_UINT8(0, r);
    TEST_ASSERT_FALSE(factoryButtonLook(FBTN_WIFI, 0, false, r, g, bl));   // ohne WLAN
    TEST_ASSERT_TRUE(factoryButtonLook(FBTN_WAIT, 0, true, r, g, bl));
    TEST_ASSERT_EQUAL_UINT8(40, r);
    TEST_ASSERT_TRUE(factoryButtonLook(FBTN_WAIT, 120, true, r, g, bl));
    TEST_ASSERT_EQUAL_UINT8(0, r);                                          // blinkt
    TEST_ASSERT_TRUE(factoryButtonLook(FBTN_ARMED, 120, true, r, g, bl));
    TEST_ASSERT_EQUAL_UINT8(40, r);
    TEST_ASSERT_TRUE(factoryButtonLook(FBTN_TOO_LONG, 0, true, r, g, bl));
    TEST_ASSERT_EQUAL_UINT8(0, r + g + bl);
}

void test_lua_confirm_two_steps() {
    FactoryLuaConfirm c;
    TEST_ASSERT_EQUAL_UINT8(3, LuaMenu::optionCount(FACTORY_LUA_OPTIONS));
    TEST_ASSERT_EQUAL_UINT8(0, c.value(0));
    TEST_ASSERT_FALSE(c.set(2, 100));            // JA ohne Sicher? zaehlt nicht
    TEST_ASSERT_EQUAL_UINT8(0, c.value(100));
    TEST_ASSERT_FALSE(c.set(1, 1000));
    TEST_ASSERT_EQUAL_UINT8(1, c.value(5000));
    TEST_ASSERT_EQUAL_UINT8(0, c.value(11000));  // nach 10 s wieder Nein
    TEST_ASSERT_FALSE(c.set(2, 11000));          // zu spaet
    TEST_ASSERT_FALSE(c.set(1, 20000));
    TEST_ASSERT_FALSE(c.set(0, 21000));          // Nein bricht ab
    TEST_ASSERT_FALSE(c.set(2, 22000));
    TEST_ASSERT_FALSE(c.set(1, 30000));
    TEST_ASSERT_TRUE(c.set(2, 39999));           // innerhalb 10 s
    TEST_ASSERT_EQUAL_UINT8(2, c.value(40000));
    TEST_ASSERT_FALSE(c.set(2, 40001));          // nur einmal
}

static int  hResets = 0, hUndos = 0;
static bool hSounds = false, hUndoAvail = false;
static void tReset(bool snd) { hResets++; hSounds = snd; }
static void tUndo()          { hUndos++; }
static bool tHasUndo()       { return hUndoAvail; }

void test_lua_folder_and_hooks() {
    static LuaItem items[8];
    LuaMenu m(items, 8);
    m.clear();
    factoryLuaAdd(m, 40);
    const LuaItem* f = m.find(40);
    TEST_ASSERT_NOT_NULL(f);
    TEST_ASSERT_EQUAL_UINT8(LUA_FOLDER, f->type);
    TEST_ASSERT_EQUAL_STRING("Werkseinstellung", f->name);
    const LuaItem* snd = m.find(41); const LuaItem* rs = m.find(42); const LuaItem* un = m.find(43);
    TEST_ASSERT_NOT_NULL(snd); TEST_ASSERT_NOT_NULL(rs); TEST_ASSERT_NOT_NULL(un);
    TEST_ASSERT_EQUAL_UINT8(40, rs->parent);
    TEST_ASSERT_EQUAL_UINT8(2, rs->max);
    FactoryLuaHooks h = { tReset, tUndo, tHasUndo, true };
    factoryLuaHooks(&h);
    char buf[LUA_VIEW_BUF];
    LuaView v = {}; un->view(un->arg, v, buf);
    TEST_ASSERT_TRUE(v.hidden);                    // keine Rueckhol-Kopie
    hUndoAvail = true; v = {}; un->view(un->arg, v, buf);
    TEST_ASSERT_FALSE(v.hidden);
    v = {}; snd->view(snd->arg, v, buf);
    TEST_ASSERT_FALSE(v.hidden);                   // Modul mit Sounds
    crsf_set_millis(1000);
    snd->set(snd->arg, 1);
    rs->set(rs->arg, 2);                           // ohne Sicher?
    TEST_ASSERT_EQUAL_INT(0, hResets);
    rs->set(rs->arg, 1);
    TEST_ASSERT_EQUAL_UINT8(1, rs->get(rs->arg));
    crsf_set_millis(5000);
    rs->set(rs->arg, 2);
    TEST_ASSERT_EQUAL_INT(1, hResets);
    TEST_ASSERT_TRUE(hSounds);
    un->set(un->arg, 1);
    TEST_ASSERT_EQUAL_INT(1, hUndos);
    FactoryLuaHooks h2 = { tReset, tUndo, tHasUndo, false };
    factoryLuaHooks(&h2);
    v = {}; snd->view(snd->arg, v, buf);
    TEST_ASSERT_TRUE(v.hidden);                    // Modul ohne Sounds
    factoryLuaHooks(nullptr);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_button_needs_release_first);
    RUN_TEST(test_button_release_windows);
    RUN_TEST(test_button_phases_and_led);
    RUN_TEST(test_lua_confirm_two_steps);
    RUN_TEST(test_lua_folder_and_hooks);
    return UNITY_END();
}

#endif
