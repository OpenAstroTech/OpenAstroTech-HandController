// Setup seeding (src/MenuCommands.hpp): the Setup menu's editors show the
// mount's hour angle, local time, date and UTC offset, read from cached
// replies (:GH# compact HHMMSS#, :GL# HH:MM:SS#, :GC# MM/DD/YY#, :GG# sHH#)
// whenever the Setup menu is shown. As with the Target form, edits win:
// each form keeps the user's values until its Store action lets the menu
// re-read the mount.
#include "TestHarness.hpp"
#include <unity.h>

#include "MenuCommands.hpp"
#include <string.h>

// -- replies -----------------------------------------------------------------

void test_parse_ha_reply_reads_hours_and_minutes()
{
    uint8_t hours = 0;
    uint8_t minutes = 0;
    TEST_ASSERT_TRUE(parseHaReply("091523#", &hours, &minutes));
    TEST_ASSERT_EQUAL_UINT8(9, hours);
    TEST_ASSERT_EQUAL_UINT8(15, minutes);

    TEST_ASSERT_TRUE(parseHaReply("234511", &hours, &minutes));  // terminator optional
    TEST_ASSERT_EQUAL_UINT8(23, hours);
    TEST_ASSERT_EQUAL_UINT8(45, minutes);
}

// No reply, a partial reply, or the mount's one-character "not understood"
// answer: false, outputs untouched.
void test_parse_ha_reply_rejects_malformed_replies()
{
    uint8_t hours = 7;
    uint8_t minutes = 8;
    TEST_ASSERT_FALSE(parseHaReply("", &hours, &minutes));
    TEST_ASSERT_FALSE(parseHaReply(nullptr, &hours, &minutes));
    TEST_ASSERT_FALSE(parseHaReply("0915#", &hours, &minutes));
    TEST_ASSERT_FALSE(parseHaReply("0915ab#", &hours, &minutes));
    TEST_ASSERT_FALSE(parseHaReply("0", &hours, &minutes));
    TEST_ASSERT_EQUAL_UINT8(7, hours);
    TEST_ASSERT_EQUAL_UINT8(8, minutes);
}

void test_parse_local_time_reply()
{
    uint8_t hours = 0;
    uint8_t minutes = 0;
    uint8_t seconds = 0;
    TEST_ASSERT_TRUE(parseLocalTimeReply("22:45:07#", &hours, &minutes, &seconds));
    TEST_ASSERT_EQUAL_UINT8(22, hours);
    TEST_ASSERT_EQUAL_UINT8(45, minutes);
    TEST_ASSERT_EQUAL_UINT8(7, seconds);

    TEST_ASSERT_TRUE(parseLocalTimeReply("00:00:00", &hours, &minutes, &seconds));
    TEST_ASSERT_EQUAL_UINT8(0, hours);
    TEST_ASSERT_FALSE(parseLocalTimeReply("22:45#", &hours, &minutes, &seconds));
    TEST_ASSERT_FALSE(parseLocalTimeReply("22-45-07#", &hours, &minutes, &seconds));
    TEST_ASSERT_FALSE(parseLocalTimeReply("0", &hours, &minutes, &seconds));
    TEST_ASSERT_EQUAL_UINT8(0, hours);  // untouched by the failures
    TEST_ASSERT_EQUAL_UINT8(0, seconds);
}

void test_parse_date_reply()
{
    uint8_t month = 0;
    uint8_t day = 0;
    uint8_t year = 0;
    TEST_ASSERT_TRUE(parseDateReply("11/30/26#", &month, &day, &year));
    TEST_ASSERT_EQUAL_UINT8(11, month);
    TEST_ASSERT_EQUAL_UINT8(30, day);
    TEST_ASSERT_EQUAL_UINT8(26, year);

    TEST_ASSERT_TRUE(parseDateReply("01/02/00", &month, &day, &year));
    TEST_ASSERT_EQUAL_UINT8(1, month);
    TEST_ASSERT_EQUAL_UINT8(0, year);
    TEST_ASSERT_FALSE(parseDateReply("11/30#", &month, &day, &year));
    TEST_ASSERT_FALSE(parseDateReply("11-30-26#", &month, &day, &year));
    TEST_ASSERT_FALSE(parseDateReply("0", &month, &day, &year));
    TEST_ASSERT_EQUAL_UINT8(1, month);
}

void test_parse_utc_offset_reply()
{
    int offset = 99;
    TEST_ASSERT_TRUE(parseUtcOffsetReply("-08#", &offset));
    TEST_ASSERT_EQUAL_INT(-8, offset);
    TEST_ASSERT_TRUE(parseUtcOffsetReply("+00#", &offset));
    TEST_ASSERT_EQUAL_INT(0, offset);
    TEST_ASSERT_TRUE(parseUtcOffsetReply("+2#", &offset));  // unpadded hours accepted
    TEST_ASSERT_EQUAL_INT(2, offset);
    TEST_ASSERT_FALSE(parseUtcOffsetReply("08#", &offset));
    TEST_ASSERT_FALSE(parseUtcOffsetReply("-#", &offset));
    TEST_ASSERT_FALSE(parseUtcOffsetReply("0", &offset));
    TEST_ASSERT_EQUAL_INT(2, offset);
}

// -- editor values -----------------------------------------------------------

void test_setup_editor_values_follow_the_state()
{
    SetupState state;
    initSetupState(&state);
    seedHaState(&state, 9, 5);
    seedDateState(&state, 11, 30, 26);
    seedTimeState(&state, 22, 45, 7);
    seedUtcState(&state, -8);
    char buf[8];
    TEST_ASSERT_TRUE(setupEditorValue(&state, ID_SETUP_HA_HOURS, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("9", buf);
    TEST_ASSERT_TRUE(setupEditorValue(&state, ID_SETUP_HA_MINUTES, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("5", buf);
    TEST_ASSERT_TRUE(setupEditorValue(&state, ID_SETUP_DATE_MONTH, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("11", buf);
    TEST_ASSERT_TRUE(setupEditorValue(&state, ID_SETUP_DATE_YEAR, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("26", buf);
    TEST_ASSERT_TRUE(setupEditorValue(&state, ID_SETUP_TIME_SECONDS, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("7", buf);
    TEST_ASSERT_TRUE(setupEditorValue(&state, ID_SETUP_UTC, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("-8", buf);
    // Store actions and other menus' items are not editors.
    TEST_ASSERT_FALSE(setupEditorValue(&state, ID_SETUP_HA_STORE, buf, sizeof(buf)));
    TEST_ASSERT_FALSE(setupEditorValue(&state, ID_TARGET_RA_HOURS, buf, sizeof(buf)));
}

// -- edits win until stored ---------------------------------------------------

// Seeding copies the values and clears the form's edited bit; confirming
// an editor raises only its own form's bit; a store clears it again.
void test_edits_are_kept_per_form_until_stored()
{
    SetupState state;
    initSetupState(&state);
    TEST_ASSERT_EQUAL_UINT8(0, state.editedForms);

    seedHaState(&state, 9, 15);
    TEST_ASSERT_EQUAL_UINT8(9, state.haHours);
    TEST_ASSERT_EQUAL_UINT8(15, state.haMinutes);
    TEST_ASSERT_FALSE(isFormEdited(&state, SETUP_FORM_HA));

    TEST_ASSERT_TRUE(updateSetupState(&state, ID_SETUP_TIME_HOURS, "22"));
    TEST_ASSERT_FALSE(isFormEdited(&state, SETUP_FORM_HA));
    TEST_ASSERT_TRUE(isFormEdited(&state, SETUP_FORM_TIME));

    TEST_ASSERT_TRUE(updateSetupState(&state, ID_SETUP_HA_MINUTES, "30"));
    TEST_ASSERT_TRUE(isFormEdited(&state, SETUP_FORM_HA));
    TEST_ASSERT_EQUAL_UINT8(30, state.haMinutes);

    TEST_ASSERT_TRUE(updateSetupState(&state, ID_SETUP_UTC, "-5"));
    TEST_ASSERT_TRUE(isFormEdited(&state, SETUP_FORM_UTC));

    markFormStored(&state, SETUP_FORM_HA);
    TEST_ASSERT_FALSE(isFormEdited(&state, SETUP_FORM_HA));
    TEST_ASSERT_TRUE(isFormEdited(&state, SETUP_FORM_TIME));  // untouched
    TEST_ASSERT_TRUE(isFormEdited(&state, SETUP_FORM_UTC));

    // A store action is not an editor: confirming it changes nothing.
    TEST_ASSERT_FALSE(updateSetupState(&state, ID_SETUP_TIME_STORE, "1"));
}

// -- location ----------------------------------------------------------------

// :Gt# - latitude, sDD*MM ('-' is south).
void test_parse_lat_reply()
{
    uint8_t degrees = 0;
    uint8_t minutes = 0;
    bool south = true;
    TEST_ASSERT_TRUE(parseLatReply("+48*07#", &degrees, &minutes, &south));
    TEST_ASSERT_EQUAL_UINT8(48, degrees);
    TEST_ASSERT_EQUAL_UINT8(7, minutes);
    TEST_ASSERT_FALSE(south);
    TEST_ASSERT_TRUE(parseLatReply("-33*52#", &degrees, &minutes, &south));
    TEST_ASSERT_EQUAL_UINT8(33, degrees);
    TEST_ASSERT_TRUE(south);

    TEST_ASSERT_FALSE(parseLatReply("48*07#", &degrees, &minutes, &south));  // sign mandatory
    TEST_ASSERT_FALSE(parseLatReply("+4807#", &degrees, &minutes, &south));
    TEST_ASSERT_FALSE(parseLatReply("0", &degrees, &minutes, &south));
    TEST_ASSERT_EQUAL_UINT8(33, degrees);
}

// :Gg# - longitude, sDDD*MM in Meade's east-negative convention: '+' is
// west (Greenwich reads positive), '-' is east.
void test_parse_lon_reply()
{
    uint8_t degrees = 0;
    uint8_t minutes = 0;
    bool east = false;
    TEST_ASSERT_TRUE(parseLonReply("-076*30#", &degrees, &minutes, &east));
    TEST_ASSERT_EQUAL_UINT8(76, degrees);
    TEST_ASSERT_EQUAL_UINT8(30, minutes);
    TEST_ASSERT_TRUE(east);
    TEST_ASSERT_TRUE(parseLonReply("+076*30#", &degrees, &minutes, &east));
    TEST_ASSERT_FALSE(east);
    TEST_ASSERT_TRUE(parseLonReply("+000*00#", &degrees, &minutes, &east));
    TEST_ASSERT_EQUAL_UINT8(0, degrees);
    TEST_ASSERT_FALSE(east);

    TEST_ASSERT_FALSE(parseLonReply("076*30#", &degrees, &minutes, &east));
    TEST_ASSERT_FALSE(parseLonReply("-07630#", &degrees, &minutes, &east));
    TEST_ASSERT_FALSE(parseLonReply("0", &degrees, &minutes, &east));
    TEST_ASSERT_EQUAL_UINT8(0, degrees);
}

void test_location_editor_values_follow_the_state()
{
    SetupState state;
    initSetupState(&state);
    seedLatState(&state, 48, 7, false);
    seedLonState(&state, 76, 30, true);
    char buf[8];
    TEST_ASSERT_TRUE(setupEditorValue(&state, ID_SETUP_LAT_DEGREES, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("48", buf);
    TEST_ASSERT_TRUE(setupEditorValue(&state, ID_SETUP_LAT_MINUTES, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("7", buf);
    TEST_ASSERT_TRUE(setupEditorValue(&state, ID_SETUP_LAT_SOUTH, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("OFF", buf);
    TEST_ASSERT_TRUE(setupEditorValue(&state, ID_SETUP_LON_DEGREES, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("76", buf);
    TEST_ASSERT_TRUE(setupEditorValue(&state, ID_SETUP_LON_EAST, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("ON", buf);
    TEST_ASSERT_FALSE(setupEditorValue(&state, ID_SETUP_LOCATION_STORE, buf, sizeof(buf)));

    // The toggles edit like the other editors and mark their own form.
    TEST_ASSERT_TRUE(updateSetupState(&state, ID_SETUP_LAT_SOUTH, "ON"));
    TEST_ASSERT_TRUE(state.latSouth);
    TEST_ASSERT_TRUE(isFormEdited(&state, SETUP_FORM_LAT));
    TEST_ASSERT_FALSE(isFormEdited(&state, SETUP_FORM_LON));
    TEST_ASSERT_TRUE(updateSetupState(&state, ID_SETUP_LON_EAST, "OFF"));
    TEST_ASSERT_FALSE(state.lonEast);
    TEST_ASSERT_TRUE(isFormEdited(&state, SETUP_FORM_LON));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_parse_ha_reply_reads_hours_and_minutes);
    RUN_TEST(test_parse_ha_reply_rejects_malformed_replies);
    RUN_TEST(test_parse_local_time_reply);
    RUN_TEST(test_parse_date_reply);
    RUN_TEST(test_parse_utc_offset_reply);
    RUN_TEST(test_setup_editor_values_follow_the_state);
    RUN_TEST(test_edits_are_kept_per_form_until_stored);
    RUN_TEST(test_parse_lat_reply);
    RUN_TEST(test_parse_lon_reply);
    RUN_TEST(test_location_editor_values_follow_the_state);
    return UNITY_END();
}
