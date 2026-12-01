// HA seeding (src/MenuCommands.hpp): the Setup menu's HA editors show the
// mount's hour angle, read from the cached :GH# reply (compact HHMMSS#),
// when the Setup menu is opened. As with the Target form, edits are kept
// until "Store & track" lets the next opening re-read the mount.
#include "TestHarness.hpp"
#include <unity.h>

#include "MenuCommands.hpp"
#include <string.h>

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

void test_ha_editor_values_follow_the_state()
{
    SetupState state;
    initSetupState(&state);
    state.haHours = 9;
    state.haMinutes = 5;
    char buf[8];
    TEST_ASSERT_TRUE(haEditorValue(&state, ID_SETUP_HA_HOURS, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("9", buf);
    TEST_ASSERT_TRUE(haEditorValue(&state, ID_SETUP_HA_MINUTES, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("5", buf);
    TEST_ASSERT_FALSE(haEditorValue(&state, ID_SETUP_HA_STORE, buf, sizeof(buf)));
    TEST_ASSERT_FALSE(haEditorValue(&state, ID_SETUP_TIME_HOURS, buf, sizeof(buf)));
}

// Seeding copies the hour angle and clears the edited flag; confirming an
// HA editor raises it (other Setup forms do not); a store clears it again.
void test_ha_edits_are_kept_until_stored()
{
    SetupState state;
    initSetupState(&state);
    TEST_ASSERT_FALSE(state.haEdited);

    seedHaState(&state, 9, 15);
    TEST_ASSERT_EQUAL_UINT8(9, state.haHours);
    TEST_ASSERT_EQUAL_UINT8(15, state.haMinutes);
    TEST_ASSERT_FALSE(state.haEdited);

    TEST_ASSERT_TRUE(updateSetupState(&state, ID_SETUP_TIME_HOURS, "22"));
    TEST_ASSERT_FALSE(state.haEdited);

    TEST_ASSERT_TRUE(updateSetupState(&state, ID_SETUP_HA_MINUTES, "30"));
    TEST_ASSERT_TRUE(state.haEdited);
    TEST_ASSERT_EQUAL_UINT8(30, state.haMinutes);

    markHaStored(&state);
    TEST_ASSERT_FALSE(state.haEdited);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_parse_ha_reply_reads_hours_and_minutes);
    RUN_TEST(test_parse_ha_reply_rejects_malformed_replies);
    RUN_TEST(test_ha_editor_values_follow_the_state);
    RUN_TEST(test_ha_edits_are_kept_until_stored);
    return UNITY_END();
}
