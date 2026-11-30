// CoordinateGlyphs (src/CoordinateGlyphs.hpp): the letter remap the mount's
// InfoDisplay applies before drawing coordinates in Bitmap7x15 - that font
// spells the RA/DEC labels and the h/m/s degree units as custom glyphs at
// punctuation positions, so "09h00m08s" is drawn as the mount's big-font
// coordinate line.
#include "TestHarness.hpp"
#include <unity.h>

#include "CoordinateGlyphs.hpp"
#include <string.h>

void test_remaps_labels_and_units()
{
    char out[32];
    remapCoordinateGlyphs("09h00m08s", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("09<00;08=", out);
    remapCoordinateGlyphs("+90@00'00\"", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("+90(00'00\"", out);
    remapCoordinateGlyphs("RA", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("!&", out);
    remapCoordinateGlyphs("DEC", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("#$%", out);
}

void test_passes_other_characters_through()
{
    char out[32];
    remapCoordinateGlyphs("12:34:56", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("12:34:56", out);
    remapCoordinateGlyphs("-24*22", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("-24*22", out);
    remapCoordinateGlyphs("", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);
}

// A destination buffer too small for the text truncates instead of
// overrunning.
void test_truncates_to_the_buffer()
{
    char out[6];
    remapCoordinateGlyphs("09h00m08s", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("09<00", out);
    char tiny[1];
    remapCoordinateGlyphs("09h", tiny, sizeof(tiny));
    TEST_ASSERT_EQUAL_STRING("", tiny);
    remapCoordinateGlyphs("09h", tiny, 0);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_remaps_labels_and_units);
    RUN_TEST(test_passes_other_characters_through);
    RUN_TEST(test_truncates_to_the_buffer);
    return UNITY_END();
}
