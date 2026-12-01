// Stream monitor (src/MenuCommands.hpp): the PC-to-mount stream is watched
// for the Set commands that carry values the Setup menu edits - :St :Sg
// :SL :SC :SG - so the menu remembers what a planetarium or INDI pushed.
// Parsing mirrors the mount's own readers; a recognised Set clears that
// form's edited bit, because the mount now holds the pushed value.
#include "TestHarness.hpp"
#include <unity.h>

#include "MenuCommands.hpp"

void test_local_time_set_updates_the_time_form()
{
    SetupState state;
    initSetupState(&state);
    updateSetupState(&state, ID_SETUP_TIME_HOURS, "1");  // a pending edit...

    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_TIME, applyClientSetupCommand(":SL22:45:07#", &state));
    TEST_ASSERT_EQUAL_UINT8(22, state.timeHours);
    TEST_ASSERT_EQUAL_UINT8(45, state.timeMinutes);
    TEST_ASSERT_EQUAL_UINT8(7, state.timeSeconds);
    TEST_ASSERT_FALSE(isFormEdited(&state, SETUP_FORM_TIME));  // ...superseded by the PC
}

void test_date_set_updates_the_date_form()
{
    SetupState state;
    initSetupState(&state);

    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_DATE, applyClientSetupCommand(":SC11/30/26#", &state));
    TEST_ASSERT_EQUAL_UINT8(11, state.dateMonth);
    TEST_ASSERT_EQUAL_UINT8(30, state.dateDay);
    TEST_ASSERT_EQUAL_UINT8(26, state.dateYear);
}

// INDI pushes ":SG+7.0#": the mount reads the hours and ignores the rest.
void test_utc_offset_set_takes_the_fractional_form()
{
    SetupState state;
    initSetupState(&state);

    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_UTC, applyClientSetupCommand(":SG+7.0#", &state));
    TEST_ASSERT_EQUAL_INT(7, state.utcOffset);
    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_UTC, applyClientSetupCommand(":SG-08#", &state));
    TEST_ASSERT_EQUAL_INT(-8, state.utcOffset);
}

// Sign mandatory; '*' or ':' between degrees and minutes.
void test_latitude_set_updates_the_location()
{
    SetupState state;
    initSetupState(&state);

    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_LAT, applyClientSetupCommand(":St+48*07#", &state));
    TEST_ASSERT_EQUAL_UINT8(48, state.latDegrees);
    TEST_ASSERT_EQUAL_UINT8(7, state.latMinutes);
    TEST_ASSERT_FALSE(state.latSouth);

    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_LAT, applyClientSetupCommand(":St-33:52#", &state));
    TEST_ASSERT_EQUAL_UINT8(33, state.latDegrees);
    TEST_ASSERT_EQUAL_UINT8(52, state.latMinutes);
    TEST_ASSERT_TRUE(state.latSouth);
}

// Meade's east-negative convention: '+' (or no sign) is west, '-' is east.
void test_longitude_set_follows_the_east_negative_convention()
{
    SetupState state;
    initSetupState(&state);

    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_LON, applyClientSetupCommand(":Sg-076*30#", &state));
    TEST_ASSERT_EQUAL_UINT8(76, state.lonDegrees);
    TEST_ASSERT_EQUAL_UINT8(30, state.lonMinutes);
    TEST_ASSERT_TRUE(state.lonEast);

    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_LON, applyClientSetupCommand(":Sg+076*30#", &state));
    TEST_ASSERT_FALSE(state.lonEast);

    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_LON, applyClientSetupCommand(":Sg076*30#", &state));
    TEST_ASSERT_FALSE(state.lonEast);  // INDI's legacy unsigned 0..360 westward count
}

void test_unrelated_and_malformed_commands_are_ignored()
{
    SetupState state;
    initSetupState(&state);
    seedTimeState(&state, 1, 2, 3);

    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_NONE, applyClientSetupCommand(":MS#", &state));
    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_NONE, applyClientSetupCommand(":GR#", &state));
    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_NONE, applyClientSetupCommand(":Sr12:30:00#", &state));
    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_NONE, applyClientSetupCommand(nullptr, &state));
    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_NONE, applyClientSetupCommand(":SL22:45#", &state));   // no seconds
    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_NONE, applyClientSetupCommand(":St48*07#", &state));   // no sign
    TEST_ASSERT_EQUAL_UINT8(SETUP_FORM_NONE, applyClientSetupCommand(":Sg360*00#", &state));  // a full circle
    TEST_ASSERT_EQUAL_UINT8(1, state.timeHours);
    TEST_ASSERT_EQUAL_UINT8(3, state.timeSeconds);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_local_time_set_updates_the_time_form);
    RUN_TEST(test_date_set_updates_the_date_form);
    RUN_TEST(test_utc_offset_set_takes_the_fractional_form);
    RUN_TEST(test_latitude_set_updates_the_location);
    RUN_TEST(test_longitude_set_follows_the_east_negative_convention);
    RUN_TEST(test_unrelated_and_malformed_commands_are_ignored);
    return UNITY_END();
}
