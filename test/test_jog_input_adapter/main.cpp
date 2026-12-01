// RotaryAsJogInput (src/JogInputAdapter.hpp): the bridge between the OledMenu
// rotary encoder and JogController. JogController polls selectDown() and
// selectUp() in the same tick from one physical button, so each edge must
// keep its own memory of the level. The first version shared one flag and
// the down poll consumed the release before the up poll could see it: on
// hardware no click ever reached the state machine (2026-11-30) - no axis
// toggle, no click-to-stop.
#include "TestHarness.hpp"
#include <unity.h>

#include "JogInputAdapter.hpp"
#include "JogController.hpp"
#include <string.h>

// The encoder surface the adapter needs: a level for the switch plus
// latched detent counts, like OledMenu's RotaryEncoder.
class FakeEncoder
{
public:
    bool pressed = false;
    unsigned long heldMs = 0;
    int detents = 0;

    bool isUpPressed()
    {
        if (detents > 0) { detents--; return true; }
        return false;
    }
    bool isDownPressed()
    {
        if (detents < 0) { detents++; return true; }
        return false;
    }
    bool isSelectPressed() { return pressed; }
    unsigned long getSelectPressDuration() { return pressed ? heldMs : 0; }
};

static FakeEncoder encoder;
static RotaryAsJogInput<FakeEncoder> adapter;
static JogController jog;

// A fresh jog session, opened by a menu click that has already been
// released. (The harness owns setUp/tearDown, so tests call this first.)
static void startSession()
{
    encoder = FakeEncoder();
    adapter.begin(&encoder);
    jog.begin();
    jog.setActive(true);
    adapter.beginSession();
}

// Runs the state machine until it has nothing queued; returns the commands.
static String tick()
{
    String out;
    const char* cmd;
    while ((cmd = jog.tick(&adapter, 1000)) != nullptr)
    {
        out += cmd;
    }
    return out;
}

// A short click: press for ~50 ms, release.
static String click()
{
    encoder.pressed = true;
    encoder.heldMs = 50;
    String out = tick();
    encoder.pressed = false;
    encoder.heldMs = 0;
    out += tick();
    return out;
}

void test_click_while_stopped_toggles_axis()
{
    startSession();
    TEST_ASSERT_EQUAL('R', jog.activeAxis());
    click();
    TEST_ASSERT_EQUAL('D', jog.activeAxis());
}

void test_click_while_moving_stops_both_axes()
{
    startSession();
    encoder.detents = 1;  // one rung up on RA
    TEST_ASSERT_EQUAL_STRING(":XSX0.010#", tick().c_str());
    TEST_ASSERT_TRUE(jog.isMoving());

    TEST_ASSERT_EQUAL_STRING(":XSX0.000#:XSY0.000#", click().c_str());
    TEST_ASSERT_FALSE(jog.isMoving());
}

void test_long_press_exits()
{
    startSession();
    encoder.pressed = true;
    encoder.heldMs = 100;
    TEST_ASSERT_EQUAL_STRING("", tick().c_str());

    encoder.heldMs = 800;
    TEST_ASSERT_EQUAL_STRING(":XSX0.000#:XSY0.000#:XSM0#", tick().c_str());
    TEST_ASSERT_FALSE(jog.isActive());
}

// The menu fires on button-down, so the press that opened jog is still
// held when beginSession() runs. Its release must not count as anything,
// and the next real click must still work.
void test_opening_press_release_is_ignored()
{
    startSession();
    encoder.pressed = true;
    adapter.beginSession();
    encoder.pressed = false;
    TEST_ASSERT_EQUAL_STRING("", tick().c_str());
    TEST_ASSERT_EQUAL('R', jog.activeAxis());

    click();
    TEST_ASSERT_EQUAL('D', jog.activeAxis());
}

void test_detents_latched_before_the_session_are_dropped()
{
    startSession();
    encoder.detents = 2;
    adapter.beginSession();
    TEST_ASSERT_EQUAL_STRING("", tick().c_str());

    encoder.detents = 1;
    TEST_ASSERT_EQUAL_STRING(":XSX0.010#", tick().c_str());
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_click_while_stopped_toggles_axis);
    RUN_TEST(test_click_while_moving_stops_both_axes);
    RUN_TEST(test_long_press_exits);
    RUN_TEST(test_opening_press_release_is_ignored);
    RUN_TEST(test_detents_latched_before_the_session_are_dropped);
    return UNITY_END();
}
