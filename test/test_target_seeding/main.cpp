// Target form seeding (src/MenuCommands.hpp): the Target editors start from
// the scope's current position, read from the cached :GX# reply (the compact
// RA HHMMSS and DEC ±DDMMSS fields the idle screen draws). Edits are kept
// across entries into the form; only a slew to the target lets the next
// entry re-read the scope.
#include "TestHarness.hpp"
#include <unity.h>

#include "MenuCommands.hpp"
#include <string.h>

// A :GX# reply: state, activity letters, RA/DEC/TRK stepper positions,
// compact RA, compact DEC, focus position.
static const char* GX = "Tracking,---T--,123456,-23456,789,091523,+481512,0";

void test_parse_gx_position_reads_ra_and_dec()
{
    SkyCoordinate here;
    TEST_ASSERT_TRUE(parseGxPosition(GX, &here));
    TEST_ASSERT_EQUAL_UINT8(9, here.raHours);
    TEST_ASSERT_EQUAL_UINT8(15, here.raMinutes);
    TEST_ASSERT_EQUAL_UINT8(23, here.raSeconds);
    TEST_ASSERT_FALSE(here.decNegative);
    TEST_ASSERT_EQUAL_UINT8(48, here.decDegrees);
    TEST_ASSERT_EQUAL_UINT8(15, here.decMinutes);
    TEST_ASSERT_EQUAL_UINT8(12, here.decSeconds);
}

void test_parse_gx_position_reads_a_negative_dec()
{
    SkyCoordinate here;
    TEST_ASSERT_TRUE(parseGxPosition("Parked,------,0,0,0,000000,-900000,0", &here));
    TEST_ASSERT_EQUAL_UINT8(0, here.raHours);
    TEST_ASSERT_TRUE(here.decNegative);
    TEST_ASSERT_EQUAL_UINT8(90, here.decDegrees);
    TEST_ASSERT_EQUAL_UINT8(0, here.decSeconds);
}

// No mount, a partial reply or garbage: false, and the caller's coordinate
// is left exactly as it was.
void test_parse_gx_position_rejects_replies_without_a_position()
{
    SkyCoordinate here = {1, 2, 3, false, 4, 5, 6};
    TEST_ASSERT_FALSE(parseGxPosition("", &here));
    TEST_ASSERT_FALSE(parseGxPosition(nullptr, &here));
    TEST_ASSERT_FALSE(parseGxPosition("Tracking,---T--,1,2,3", &here));
    TEST_ASSERT_FALSE(parseGxPosition("Tracking,---T--,1,2,3,0915,481512,0", &here));
    TEST_ASSERT_FALSE(parseGxPosition("Tracking,---T--,1,2,3,091523,48151,0", &here));
    TEST_ASSERT_FALSE(parseGxPosition("Tracking,---T--,1,2,3,091523,*481512,0", &here));
    TEST_ASSERT_EQUAL_UINT8(1, here.raHours);
    TEST_ASSERT_EQUAL_UINT8(6, here.decSeconds);
}

// Each Target editor's value string for a coordinate; ids outside the form
// are refused.
void test_target_editor_values_follow_the_coordinate()
{
    SkyCoordinate here = {0, 5, 7, true, 61, 0, 1};  // 00h05m07s  -61d00'01"
    char buf[8];
    TEST_ASSERT_TRUE(targetEditorValue(here, ID_TARGET_RA_HOURS, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("0", buf);
    TEST_ASSERT_TRUE(targetEditorValue(here, ID_TARGET_RA_MINUTES, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("5", buf);
    TEST_ASSERT_TRUE(targetEditorValue(here, ID_TARGET_RA_SECONDS, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("7", buf);
    TEST_ASSERT_TRUE(targetEditorValue(here, ID_TARGET_DEC_SIGN, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("ON", buf);
    TEST_ASSERT_TRUE(targetEditorValue(here, ID_TARGET_DEC_DEGREES, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("61", buf);
    TEST_ASSERT_TRUE(targetEditorValue(here, ID_TARGET_DEC_MINUTES, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("0", buf);
    TEST_ASSERT_TRUE(targetEditorValue(here, ID_TARGET_DEC_SECONDS, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("1", buf);

    here.decNegative = false;
    TEST_ASSERT_TRUE(targetEditorValue(here, ID_TARGET_DEC_SIGN, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("OFF", buf);
    TEST_ASSERT_FALSE(targetEditorValue(here, ID_SETUP_HA_HOURS, buf, sizeof(buf)));
}

// Seeding copies the position and clears the edited flag; an editor confirm
// raises it; a slew clears it again so the next entry re-reads the scope.
void test_edits_are_kept_until_a_slew()
{
    TargetState state;
    initTargetState(&state);
    TEST_ASSERT_FALSE(state.edited);

    SkyCoordinate here = {9, 15, 23, false, 48, 15, 12};
    seedTargetState(&state, here);
    SkyCoordinate coord;
    targetCoordinate(&state, &coord);
    TEST_ASSERT_EQUAL_UINT8(9, coord.raHours);
    TEST_ASSERT_FALSE(state.edited);

    TEST_ASSERT_TRUE(updateTargetState(&state, ID_TARGET_RA_HOURS, "10"));
    TEST_ASSERT_TRUE(state.edited);
    targetCoordinate(&state, &coord);
    TEST_ASSERT_EQUAL_UINT8(10, coord.raHours);

    markTargetSlewn(&state);
    TEST_ASSERT_FALSE(state.edited);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_parse_gx_position_reads_ra_and_dec);
    RUN_TEST(test_parse_gx_position_reads_a_negative_dec);
    RUN_TEST(test_parse_gx_position_rejects_replies_without_a_position);
    RUN_TEST(test_target_editor_values_follow_the_coordinate);
    RUN_TEST(test_edits_are_kept_until_a_slew);
    return UNITY_END();
}
