#pragma once
#include <Arduino.h>
#include <WString.h>
#include <stdlib.h>
#include <string.h>

// Menu item ids for the on-device menu (see MenuDefinition.hpp for the menu
// definition and docs/superpowers/specs/2026-11-22-display-interaction-
// design.md for the interaction design). Globally unique; must match the
// ids in the menu definition. Each item maps to the LX200 command its
// mount-firmware counterpart performs (handlers under src/core/meade/
// MeadeParser*.cpp in OpenAstroTracker-Firmware are authoritative over its
// protocol docs).
enum MenuCommandId : uint16_t
{
    ID_MENU_ROOT = 1,
    ID_TRACKING = 2,
    ID_JOG = 3,
    ID_SUB_GOTO = 10,
    ID_GOTO_OBJECT = 100,
    ID_GOTO_HOME_Q = 110,
    ID_GOTO_HOME_NO = 111,
    ID_GOTO_HOME_YES = 112,
    ID_GOTO_PARK_Q = 120,
    ID_GOTO_PARK_NO = 121,
    ID_GOTO_PARK_YES = 122,
    ID_GOTO_UNPARK = 103,
    ID_SUB_TARGET = 20,
    ID_TARGET_RA = 200,
    ID_TARGET_DEC = 204,
    ID_TARGET_SLEW = 207,
    ID_SUB_ALIGN = 30,
    ID_ALIGN_AUTOHOME_RA_Q = 310,
    ID_ALIGN_AUTOHOME_RA_NO = 311,
    ID_ALIGN_AUTOHOME_RA_YES = 312,
    ID_ALIGN_AUTOHOME_DEC_Q = 320,
    ID_ALIGN_AUTOHOME_DEC_NO = 321,
    ID_ALIGN_AUTOHOME_DEC_YES = 322,
    ID_ALIGN_SET_HOME = 330,
    ID_ALIGN_AZ_PLUS = 340,
    ID_ALIGN_AZ_MINUS = 341,
    ID_ALIGN_ALT_PLUS = 350,
    ID_ALIGN_ALT_MINUS = 351,
    ID_SUB_SETUP = 40,
    ID_SETUP_HA = 402,
    ID_SETUP_HA_STORE = 404,
    ID_SETUP_DATE = 410,
    ID_SETUP_DATE_STORE = 413,
    ID_SETUP_TIME = 420,
    ID_SETUP_TIME_STORE = 423,
    ID_SETUP_UTC = 430,
    ID_SETUP_UTC_STORE = 431,
    ID_SETUP_LAT = 440,
    ID_SETUP_LOCATION_STORE = 443,  // composes :St# and :Sg#
    ID_SETUP_LON = 450,
    ID_SUB_FOCUS = 50,
    ID_FOCUS_IN = 500,
    ID_FOCUS_OUT = 501,
    ID_FOCUS_STOP = 502,
    ID_FOCUS_RATE = 503,
    ID_STOP_ALL = 90,
    ID_MENU_EXIT = 99,
};

// A place in the sky: the target of a Goto (a point of interest or the
// Target form's state).
struct SkyCoordinate
{
    uint8_t raHours;
    uint8_t raMinutes;
    uint8_t raSeconds;
    bool decNegative;
    uint8_t decDegrees;
    uint8_t decMinutes;
    uint8_t decSeconds;
};

// The Target form's editor state, updated from each item's confirm.
// `edited` is set by the first confirmed edit after a seed and cleared by
// markTargetSlewn(): while it is set, entering the form keeps the user's
// values; once clear, the next entry re-reads the scope's position.
struct TargetState
{
    SkyCoordinate target;
    bool edited;
};

// The Setup menu's forms; bits of SetupState::editedForms.
enum SetupForm
{
    SETUP_FORM_NONE = 0,
    SETUP_FORM_HA   = 1,
    SETUP_FORM_DATE = 2,
    SETUP_FORM_TIME = 4,
    SETUP_FORM_UTC  = 8,
    SETUP_FORM_LAT  = 16,
    SETUP_FORM_LON  = 32
};

// The Setup forms' editor state (HA, date, time, UTC offset, site
// location), updated from each item's confirm and from the PC-to-mount
// stream (applyClientSetupCommand). `editedForms` has a form's bit set
// from a confirmed edit until markFormStored(): while set, that form's
// editors keep the user's values instead of following the mount.
struct SetupState
{
    uint8_t haHours;
    uint8_t haMinutes;
    uint8_t editedForms;
    uint8_t dateMonth;
    uint8_t dateDay;
    uint8_t dateYear;   // 2-digit year, as :SC takes it
    uint8_t timeHours;
    uint8_t timeMinutes;
    uint8_t timeSeconds;
    int utcOffset;
    uint8_t latDegrees;
    uint8_t latMinutes;
    bool latSouth;
    uint8_t lonDegrees;
    uint8_t lonMinutes;
    bool lonEast;       // the menu speaks east/west; Meade's :Sg/:Gg are east-negative
};

// Maps a menu item id to the single LX200 command the mount should
// receive, or nullptr for containers/editors/composites (composites are
// built with the compose helpers below), the confirm screens' "No"
// actions, and items with no mount side effect. Any LX200 command may be
// returned: MessageJob reads the reply of a command it does not list as
// one '#'-terminated string, and its table holds only the exceptions.
inline const char* menuIdToCommand(uint16_t id)
{
    switch (id)
    {
        // Confirm-screen Yes actions and the direct actions.
        case ID_GOTO_HOME_YES: return ":hF#";
        case ID_GOTO_PARK_YES: return ":hP#";
        // The firmware's Unpark merely restarts tracking; :hU# does exactly
        // that and answers "1".
        case ID_GOTO_UNPARK: return ":hU#";
        // Hall-sensor auto-home. The direction letter is mandatory and
        // UPPERCASE (the mount's movement parser matches 'R'/'L' for RA and
        // 'U'/'D' for DEC byte-exactly and rejects anything else with "0"
        // and no motion); these are the builder-tunable defaults.
        case ID_ALIGN_AUTOHOME_RA_YES: return ":MHRR#";
        case ID_ALIGN_AUTOHOME_DEC_YES: return ":MHDU#";
        // CTRL menu's set-current-as-home.
        case ID_ALIGN_SET_HOME: return ":SHP#";
        // The firmware's arc-minute AZ/ALT adjustments, one arcminute at a
        // time.
        case ID_ALIGN_AZ_PLUS:   return ":MAZ+1.0#";
        case ID_ALIGN_AZ_MINUS:  return ":MAZ-1.0#";
        case ID_ALIGN_ALT_PLUS:  return ":MAL+1.0#";
        case ID_ALIGN_ALT_MINUS: return ":MAL-1.0#";
        case ID_FOCUS_IN:   return ":F+#";
        case ID_FOCUS_OUT:  return ":F-#";
        case ID_FOCUS_STOP: return ":FQ#";
        // The panic gesture: stops everything INCLUDING tracking (:Qa#
        // would only stop manual moves).
        case ID_STOP_ALL: return ":Q#";
        default: return nullptr;
    }
}

// Maps the Tracking toggle's ON/OFF payload to the tracking commands.
inline const char* trackingToggleToCommand(const char* onOff)
{
    if (onOff == nullptr) return nullptr;
    if (strcmp(onOff, "ON") == 0)  return ":MT1#";
    if (strcmp(onOff, "OFF") == 0) return ":MT0#";
    return nullptr;
}

// Maps the (unused today) Move-rate list to rate commands, kept for the
// sim and any future rate picker.
inline const char* rateOptionToCommand(const char* option)
{
    if (option == nullptr) return nullptr;
    if (strcmp(option, "Guide") == 0)  return ":RG#";
    if (strcmp(option, "Center") == 0) return ":RC#";
    if (strcmp(option, "Find") == 0)   return ":RM#";
    if (strcmp(option, "Max") == 0)    return ":RS#";
    return nullptr;
}

// Maps the Focus "Rate" list item's selected option to a speed preset.
inline const char* focusRateOptionToCommand(const char* option)
{
    if (option == nullptr) return nullptr;
    if (strcmp(option, "1 (smallest)") == 0) return ":F1#";
    if (strcmp(option, "2 (small)") == 0)    return ":F2#";
    if (strcmp(option, "3 (large)") == 0)    return ":F3#";
    if (strcmp(option, "4 (largest)") == 0)  return ":F4#";
    return nullptr;
}

// The mount firmware's points of interest (c722_menuPOI.hpp), in its
// order, behind the menu option texts.
struct PoiEntry
{
    const char* name;
    SkyCoordinate coord;
};

static const PoiEntry POINTS_OF_INTEREST[] = {
    {"Polaris",            {3,  0,  8,  false, 89, 21, 6}},
    {"Altair",             {19, 51, 45, false, 8,  55, 15}},
    {"Arcturus",           {14, 16, 37, false, 19, 5,  21}},
    {"Big Dipper",         {12, 16, 26, false, 56, 55, 7}},
    {"Cederblad 214",      {0,  5,  46, false, 67, 16, 45}},
    {"Deneb (Cygnus)",     {20, 42, 7,  false, 45, 21, 12}},
    {"Elephant Trunk",     {21, 39, 44, false, 57, 35, 31}},
    {"Heart Nebula",       {2,  34, 57, false, 61, 31, 17}},
    {"Lagoon Nebula",      {18, 5,  2,  true,  24, 22, 52}},
    {"M31 Andromeda",      {0,  43, 52, false, 41, 22, 53}},
    {"M33 Triangulum",     {1,  35, 2,  false, 30, 46, 5}},
    {"M42 Orion Nebula",   {5,  36, 18, true,  5,  22, 44}},
    {"M51 Whirlpool",      {13, 30, 45, false, 47, 5,  21}},
    {"M63 Sunflower",      {13, 16, 45, false, 41, 55, 14}},
    {"M81 Bodes Galaxy",   {9,  57, 13, false, 68, 58, 1}},
    {"M101 Pinwheel",      {14, 3,  56, false, 54, 15, 0}},
    {"Navi",               {0,  57, 57, false, 60, 49, 33}},
    {"Pleiades 7 Sisters", {3,  48, 15, false, 24, 10, 54}},
    {"Soul Nebula",        {2,  52, 47, false, 60, 30, 56}},
    {"Vega",               {18, 37, 37, false, 38, 48, 7}},
    {"Veil Nebula",        {20, 51, 28, false, 30, 59, 30}},
};

// Looks up a point of interest by its menu option text.
inline bool poiCoordinates(const char* name, SkyCoordinate* out)
{
    if (name == nullptr || out == nullptr)
    {
        return false;
    }
    for (unsigned i = 0; i < sizeof(POINTS_OF_INTEREST) / sizeof(POINTS_OF_INTEREST[0]); i++)
    {
        if (strcmp(name, POINTS_OF_INTEREST[i].name) == 0)
        {
            *out = POINTS_OF_INTEREST[i].coord;
            return true;
        }
    }
    return false;
}

inline void initTargetState(TargetState* state)
{
    memset(state, 0, sizeof(TargetState));
}

// Parses exactly `expectedCount` '|'-separated decimal integers from a
// MultiInteger payload (e.g. "12|34|56" or "-76|30|0"). When `firstNegative`
// is non-null, a leading '-' on the first token sets *firstNegative = true
// (including "-0|...") and parts[0] receives its unsigned magnitude.
// Returns false without partial commits when the token count or syntax fails.
inline bool parsePipeParts(const char* value, long* parts, uint8_t expectedCount, bool* firstNegative)
{
    if (value == nullptr || parts == nullptr || expectedCount == 0)
    {
        return false;
    }
    bool neg = false;
    const char* p = value;
    for (uint8_t i = 0; i < expectedCount; i++)
    {
        const char* sep = strchr(p, '|');
        const char* tokEnd = (sep != nullptr) ? sep : (p + strlen(p));
        if (tokEnd == p)
        {
            return false;
        }
        const char* numStart = p;
        if (i == 0 && firstNegative != nullptr)
        {
            if (*numStart == '-')
            {
                neg = true;
                numStart++;
            }
            else if (*numStart == '+')
            {
                numStart++;
            }
            if (numStart >= tokEnd || *numStart < '0' || *numStart > '9')
            {
                return false;
            }
        }
        else
        {
            const char* check = numStart;
            if (*check == '-' || *check == '+')
            {
                check++;
            }
            if (check >= tokEnd || *check < '0' || *check > '9')
            {
                return false;
            }
        }
        char* end = nullptr;
        long val = strtol(numStart, &end, 10);
        if (end != tokEnd)
        {
            return false;
        }
        parts[i] = val;
        if (i + 1 < expectedCount)
        {
            if (sep == nullptr)
            {
                return false;
            }
            p = sep + 1;
        }
        else if (sep != nullptr)
        {
            return false;  // unexpected extra tokens
        }
    }
    if (firstNegative != nullptr)
    {
        *firstNegative = neg;
    }
    return true;
}

// Applies a Target editor item's confirmed value to the state; returns
// false when the id is not part of the form or the payload is malformed. A
// confirmed edit makes the form "edited": entering it again keeps the
// user's values.
inline bool updateTargetState(TargetState* state, uint16_t id, const char* value)
{
    if (state == nullptr || value == nullptr)
    {
        return false;
    }
    long parts[3] = {0, 0, 0};
    bool neg = false;
    switch (id)
    {
        case ID_TARGET_RA:
            if (!parsePipeParts(value, parts, 3, nullptr)) return false;
            state->target.raHours   = (uint8_t) parts[0];
            state->target.raMinutes = (uint8_t) parts[1];
            state->target.raSeconds = (uint8_t) parts[2];
            break;
        case ID_TARGET_DEC:
            if (!parsePipeParts(value, parts, 3, &neg)) return false;
            state->target.decNegative = neg;
            state->target.decDegrees  = (uint8_t) parts[0];
            state->target.decMinutes  = (uint8_t) parts[1];
            state->target.decSeconds  = (uint8_t) parts[2];
            break;
        default:
            return false;
    }
    state->edited = true;
    return true;
}

// Seeds the form from a scope position; the form counts as unedited until
// the user confirms a change.
inline void seedTargetState(TargetState* state, const SkyCoordinate& here)
{
    if (state == nullptr)
    {
        return;
    }
    state->target = here;
    state->edited = false;
}

// A slew to the target was commanded: the next entry into the form
// re-reads the scope's position instead of keeping the slewed values.
inline void markTargetSlewn(TargetState* state)
{
    if (state != nullptr)
    {
        state->edited = false;
    }
}

inline bool allDigits(const char* s, size_t n)
{
    for (size_t i = 0; i < n; i++)
    {
        if (s[i] < '0' || s[i] > '9')
        {
            return false;
        }
    }
    return true;
}

inline uint8_t twoDigits(const char* s)
{
    return (uint8_t) ((s[0] - '0') * 10 + (s[1] - '0'));
}

// Reads the scope's current position out of a cached :GX# reply:
// comma-separated fields, the compact RA (HHMMSS) sixth and the compact DEC
// (±DDMMSS) seventh. Returns false - leaving *out untouched - when the
// reply carries no such fields (no mount, a partial reply).
inline bool parseGxPosition(const char* gx, SkyCoordinate* out)
{
    if (gx == nullptr || out == nullptr)
    {
        return false;
    }
    SkyCoordinate here;
    const char* p = gx;
    for (int field = 0; field <= 6 && p != nullptr; field++)
    {
        const char* end = strchr(p, ',');
        const size_t len = end != nullptr ? (size_t) (end - p) : strlen(p);
        if (field == 5)
        {
            if (len != 6 || !allDigits(p, 6))
            {
                return false;
            }
            here.raHours = twoDigits(p);
            here.raMinutes = twoDigits(p + 2);
            here.raSeconds = twoDigits(p + 4);
        }
        else if (field == 6)
        {
            if (len != 7 || (p[0] != '+' && p[0] != '-') || !allDigits(p + 1, 6))
            {
                return false;
            }
            here.decNegative = (p[0] == '-');
            here.decDegrees = twoDigits(p + 1);
            here.decMinutes = twoDigits(p + 3);
            here.decSeconds = twoDigits(p + 5);
            *out = here;
            return true;
        }
        p = end != nullptr ? end + 1 : nullptr;
    }
    return false;
}

// Formats a Target editor's MultiInteger payload string (as
// Menu::setItemValueById takes it) for a coordinate; returns false for ids
// outside the Target form.
inline bool targetEditorValue(const SkyCoordinate& c, uint16_t id, char* out, size_t outSize)
{
    if (out == nullptr || outSize == 0)
    {
        return false;
    }
    switch (id)
    {
        case ID_TARGET_RA:
            snprintf(out, outSize, "%u|%u|%u", c.raHours, c.raMinutes, c.raSeconds);
            return true;
        case ID_TARGET_DEC:
            snprintf(out, outSize, "%s%u|%u|%u",
                     c.decNegative ? "-" : "", c.decDegrees, c.decMinutes, c.decSeconds);
            return true;
        default:
            return false;
    }
}

inline void targetCoordinate(const TargetState* state, SkyCoordinate* out)
{
    *out = state->target;
}

inline void initSetupState(SetupState* state)
{
    memset(state, 0, sizeof(SetupState));
}

// The form a Setup editor id belongs to (SETUP_FORM_NONE for store actions
// and anything else).
inline uint8_t setupFormForEditor(uint16_t id)
{
    switch (id)
    {
        case ID_SETUP_HA:   return SETUP_FORM_HA;
        case ID_SETUP_DATE: return SETUP_FORM_DATE;
        case ID_SETUP_TIME: return SETUP_FORM_TIME;
        case ID_SETUP_UTC:  return SETUP_FORM_UTC;
        case ID_SETUP_LAT:  return SETUP_FORM_LAT;
        case ID_SETUP_LON:  return SETUP_FORM_LON;
        default:            return SETUP_FORM_NONE;
    }
}

inline bool isFormEdited(const SetupState* state, uint8_t form)
{
    return state != nullptr && (state->editedForms & form) != 0;
}

// A form's Store action was commanded: the next poll re-reads the mount
// instead of keeping the stored values.
inline void markFormStored(SetupState* state, uint8_t form)
{
    if (state != nullptr)
    {
        state->editedForms &= (uint8_t) ~form;
    }
}

// -- reply parsers: each returns false, outputs untouched, for a missing,
// partial or non-numeric reply (the mount answers a command it does not
// understand with one character). Terminators are optional.

// :XGH# - hour angle, compact HHMMSS.
inline bool parseHaReply(const char* reply, uint8_t* hours, uint8_t* minutes)
{
    if (reply == nullptr || hours == nullptr || minutes == nullptr
        || strlen(reply) < 6 || !allDigits(reply, 6))
    {
        return false;
    }
    *hours = twoDigits(reply);
    *minutes = twoDigits(reply + 2);
    return true;
}

// :GL# - local time, HH:MM:SS.
inline bool parseLocalTimeReply(const char* reply, uint8_t* hours, uint8_t* minutes, uint8_t* seconds)
{
    if (reply == nullptr || hours == nullptr || minutes == nullptr || seconds == nullptr
        || strlen(reply) < 8 || reply[2] != ':' || reply[5] != ':'
        || !allDigits(reply, 2) || !allDigits(reply + 3, 2) || !allDigits(reply + 6, 2))
    {
        return false;
    }
    *hours = twoDigits(reply);
    *minutes = twoDigits(reply + 3);
    *seconds = twoDigits(reply + 6);
    return true;
}

// :GC# - date, MM/DD/YY (the 2-digit year :SC takes).
inline bool parseDateReply(const char* reply, uint8_t* month, uint8_t* day, uint8_t* year)
{
    if (reply == nullptr || month == nullptr || day == nullptr || year == nullptr
        || strlen(reply) < 8 || reply[2] != '/' || reply[5] != '/'
        || !allDigits(reply, 2) || !allDigits(reply + 3, 2) || !allDigits(reply + 6, 2))
    {
        return false;
    }
    *month = twoDigits(reply);
    *day = twoDigits(reply + 3);
    *year = twoDigits(reply + 6);
    return true;
}

// :GG# - UTC offset, sHH with an explicit sign (hours padded by the mount,
// but a single digit is accepted too).
inline bool parseUtcOffsetReply(const char* reply, int* offset)
{
    if (reply == nullptr || offset == nullptr || strlen(reply) < 3
        || (reply[0] != '+' && reply[0] != '-') || reply[1] < '0' || reply[1] > '9')
    {
        return false;
    }
    *offset = (int) strtol(reply + 1, nullptr, 10);
    if (reply[0] == '-')
    {
        *offset = -*offset;
    }
    return true;
}

// -- seeds: copy the mount's values into a form and clear its edited bit,
// so the form counts as unedited until the user confirms a change.

inline void seedHaState(SetupState* state, uint8_t hours, uint8_t minutes)
{
    if (state == nullptr)
    {
        return;
    }
    state->haHours = hours;
    state->haMinutes = minutes;
    markFormStored(state, SETUP_FORM_HA);
}

inline void seedDateState(SetupState* state, uint8_t month, uint8_t day, uint8_t year)
{
    if (state == nullptr)
    {
        return;
    }
    state->dateMonth = month;
    state->dateDay = day;
    state->dateYear = year;
    markFormStored(state, SETUP_FORM_DATE);
}

inline void seedTimeState(SetupState* state, uint8_t hours, uint8_t minutes, uint8_t seconds)
{
    if (state == nullptr)
    {
        return;
    }
    state->timeHours = hours;
    state->timeMinutes = minutes;
    state->timeSeconds = seconds;
    markFormStored(state, SETUP_FORM_TIME);
}

inline void seedUtcState(SetupState* state, int offset)
{
    if (state == nullptr)
    {
        return;
    }
    state->utcOffset = offset;
    markFormStored(state, SETUP_FORM_UTC);
}

// -- location: the menu speaks north/south and east/west; Meade's longitude
// is east-negative ('+' is west, and Greenwich reads positive).

// :Gt# - latitude, sDD*MM ('-' is south).
inline bool parseLatReply(const char* reply, uint8_t* degrees, uint8_t* minutes, bool* south)
{
    if (reply == nullptr || degrees == nullptr || minutes == nullptr || south == nullptr
        || strlen(reply) < 6 || (reply[0] != '+' && reply[0] != '-')
        || !allDigits(reply + 1, 2) || (reply[3] != '*' && reply[3] != ':') || !allDigits(reply + 4, 2))
    {
        return false;
    }
    *degrees = twoDigits(reply + 1);
    *minutes = twoDigits(reply + 4);
    *south = (reply[0] == '-');
    return true;
}

// :Gg# - longitude, sDDD*MM ('-' is east).
inline bool parseLonReply(const char* reply, uint8_t* degrees, uint8_t* minutes, bool* east)
{
    if (reply == nullptr || degrees == nullptr || minutes == nullptr || east == nullptr
        || strlen(reply) < 7 || (reply[0] != '+' && reply[0] != '-')
        || !allDigits(reply + 1, 3) || (reply[4] != '*' && reply[4] != ':') || !allDigits(reply + 5, 2))
    {
        return false;
    }
    *degrees = (uint8_t) (twoDigits(reply + 1) * 10 + (reply[3] - '0'));
    *minutes = twoDigits(reply + 5);
    *east = (reply[0] == '-');
    return true;
}

inline void seedLatState(SetupState* state, uint8_t degrees, uint8_t minutes, bool south)
{
    if (state == nullptr)
    {
        return;
    }
    state->latDegrees = degrees;
    state->latMinutes = minutes;
    state->latSouth = south;
    markFormStored(state, SETUP_FORM_LAT);
}

inline void seedLonState(SetupState* state, uint8_t degrees, uint8_t minutes, bool east)
{
    if (state == nullptr)
    {
        return;
    }
    state->lonDegrees = degrees;
    state->lonMinutes = minutes;
    state->lonEast = east;
    markFormStored(state, SETUP_FORM_LON);
}

// Formats a Setup editor's value string (as Menu::setItemValueById takes
// it); returns false for ids that are not Setup editors. Lat uses +N / -S
// and Lon uses +E / -W (matching GPS / OAT's LCD; Meade's east-negative
// wire sign is applied by composeLongitudeCommand).
inline bool setupEditorValue(const SetupState* state, uint16_t id, char* out, size_t outSize)
{
    if (state == nullptr || out == nullptr || outSize == 0)
    {
        return false;
    }
    switch (id)
    {
        case ID_SETUP_HA:
            snprintf(out, outSize, "%u|%u", state->haHours, state->haMinutes);
            return true;
        case ID_SETUP_DATE:
            snprintf(out, outSize, "%u|%u|%u", state->dateMonth, state->dateDay, state->dateYear);
            return true;
        case ID_SETUP_TIME:
            snprintf(out, outSize, "%u|%u|%u", state->timeHours, state->timeMinutes, state->timeSeconds);
            return true;
        case ID_SETUP_UTC:
            snprintf(out, outSize, "%d", state->utcOffset);
            return true;
        case ID_SETUP_LAT:
            snprintf(out, outSize, "%s%u|%u", state->latSouth ? "-" : "", state->latDegrees, state->latMinutes);
            return true;
        case ID_SETUP_LON:
            snprintf(out, outSize, "%s%u|%u", state->lonEast ? "" : "-", state->lonDegrees, state->lonMinutes);
            return true;
        default:
            return false;
    }
}

// Applies a Setup editor item's confirmed value to the state and marks its
// form edited; returns false when the id is not a Setup editor or the
// payload is malformed. The date year is kept as the 2-digit form :SC takes.
inline bool updateSetupState(SetupState* state, uint16_t id, const char* value)
{
    if (state == nullptr || value == nullptr)
    {
        return false;
    }
    long parts[3] = {0, 0, 0};
    bool neg = false;
    switch (id)
    {
        case ID_SETUP_HA:
            if (!parsePipeParts(value, parts, 2, nullptr)) return false;
            state->haHours   = (uint8_t) parts[0];
            state->haMinutes = (uint8_t) parts[1];
            break;
        case ID_SETUP_DATE:
            if (!parsePipeParts(value, parts, 3, nullptr)) return false;
            state->dateMonth = (uint8_t) parts[0];
            state->dateDay   = (uint8_t) parts[1];
            state->dateYear  = (uint8_t) parts[2];
            break;
        case ID_SETUP_TIME:
            if (!parsePipeParts(value, parts, 3, nullptr)) return false;
            state->timeHours   = (uint8_t) parts[0];
            state->timeMinutes = (uint8_t) parts[1];
            state->timeSeconds = (uint8_t) parts[2];
            break;
        case ID_SETUP_UTC:
            if (!parsePipeParts(value, parts, 1, nullptr)) return false;
            state->utcOffset = (int) parts[0];
            break;
        case ID_SETUP_LAT:
            if (!parsePipeParts(value, parts, 2, &neg)) return false;
            state->latSouth   = neg;
            state->latDegrees = (uint8_t) parts[0];
            state->latMinutes = (uint8_t) parts[1];
            break;
        case ID_SETUP_LON:
            if (!parsePipeParts(value, parts, 2, &neg)) return false;
            state->lonEast    = !neg;  // + is East, - is West
            state->lonDegrees = (uint8_t) parts[0];
            state->lonMinutes = (uint8_t) parts[1];
            break;
        default:
            return false;
    }
    state->editedForms |= setupFormForEditor(id);
    return true;
}

// Composes the commands the composites enqueue, in exactly the formats the
// mount's Set parser accepts: :SrHH:MM:SS# and :Sd+DD*MM:SS# (sign and
// seconds mandatory), :SHHH:MM# (no sign, bare HH<sep>MM), :SLHH:MM:SS#,
// :SCMM/DD/YY#, :SGsHH# (sign spelled out - the mount rejects an unsigned
// offset).
inline void composeSrCommand(const SkyCoordinate* coord, char* buf, size_t bufSize)
{
    snprintf(buf, bufSize, ":Sr%02u:%02u:%02u#",
             coord->raHours, coord->raMinutes, coord->raSeconds);
}

inline void composeSdCommand(const SkyCoordinate* coord, char* buf, size_t bufSize)
{
    snprintf(buf, bufSize, ":Sd%c%02u*%02u:%02u#",
             coord->decNegative ? '-' : '+',
             coord->decDegrees, coord->decMinutes, coord->decSeconds);
}

inline void composeShCommand(const SetupState* state, char* buf, size_t bufSize)
{
    snprintf(buf, bufSize, ":SH%02u:%02u#", state->haHours, state->haMinutes);
}

inline void composeSlCommand(const SetupState* state, char* buf, size_t bufSize)
{
    snprintf(buf, bufSize, ":SL%02u:%02u:%02u#",
             state->timeHours, state->timeMinutes, state->timeSeconds);
}

inline void composeScCommand(const SetupState* state, char* buf, size_t bufSize)
{
    snprintf(buf, bufSize, ":SC%02u/%02u/%02u#",
             state->dateMonth, state->dateDay, state->dateYear);
}

inline void composeSgCommand(const SetupState* state, char* buf, size_t bufSize)
{
    snprintf(buf, bufSize, ":SG%c%u#",
             state->utcOffset < 0 ? '-' : '+',
             state->utcOffset < 0 ? (unsigned) (-state->utcOffset) : (unsigned) state->utcOffset);
}

// Site location, as the mount's Set parser reads it: :St[+-]DD*MM# ('-' is
// south) and :Sg[+-]DDD*MM# in Meade's east-negative convention ('+' is
// west, '-' is east).
inline void composeLatitudeCommand(const SetupState* state, char* buf, size_t bufSize)
{
    snprintf(buf, bufSize, ":St%c%02u*%02u#", state->latSouth ? '-' : '+',
             state->latDegrees, state->latMinutes);
}

inline void composeLongitudeCommand(const SetupState* state, char* buf, size_t bufSize)
{
    snprintf(buf, bufSize, ":Sg%c%03u*%02u#", state->lonEast ? '-' : '+',
             state->lonDegrees, state->lonMinutes);
}

// Reads a run of at most maxDigits digits at p into out; returns the number
// of digits consumed (0 when p does not start with a digit).
inline int readDigits(const char* p, int maxDigits, int* out)
{
    int n = 0;
    *out = 0;
    while (n < maxDigits && p[n] >= '0' && p[n] <= '9')
    {
        *out = *out * 10 + (p[n] - '0');
        n++;
    }
    return n;
}

// The stream monitor: recognises the Set commands that carry values the
// Setup menu edits, among the commands a PC client sends through, and
// writes them into the state the way the mount's parser reads them:
//   :SLHH:MM:SS#   :SCMM/DD/YY#   :SG[+-]H[H]...#  (INDI sends "+7.0")
//   :St[+-]DD*MM#  (':' also accepted as the separator)
//   :Sg[+-]DDD*MM# (sign optional; east-negative, a full circle rejected)
// A recognised Set returns its SetupForm bit and clears that form's edited
// bit - the mount now holds the pushed value, so a pending HC edit of it is
// superseded. Returns SETUP_FORM_NONE for anything else.
inline uint8_t applyClientSetupCommand(const char* command, SetupState* state)
{
    if (command == nullptr || state == nullptr || command[0] != ':')
    {
        return SETUP_FORM_NONE;
    }
    const char* p = command + 1;
    int sign = 0;
    if (strncmp(p, "SL", 2) == 0)
    {
        int hh = 0, mm = 0, ss = 0;
        p += 2;
        int n = readDigits(p, 2, &hh);
        if (n == 0 || p[n] != ':') return SETUP_FORM_NONE;
        p += n + 1;
        n = readDigits(p, 2, &mm);
        if (n == 0 || p[n] != ':') return SETUP_FORM_NONE;
        p += n + 1;
        if (readDigits(p, 2, &ss) == 0) return SETUP_FORM_NONE;
        seedTimeState(state, (uint8_t) hh, (uint8_t) mm, (uint8_t) ss);
        return SETUP_FORM_TIME;
    }
    if (strncmp(p, "SC", 2) == 0)
    {
        int mo = 0, dd = 0, yy = 0;
        p += 2;
        int n = readDigits(p, 2, &mo);
        if (n == 0 || p[n] != '/') return SETUP_FORM_NONE;
        p += n + 1;
        n = readDigits(p, 2, &dd);
        if (n == 0 || p[n] != '/') return SETUP_FORM_NONE;
        p += n + 1;
        if (readDigits(p, 2, &yy) == 0) return SETUP_FORM_NONE;
        seedDateState(state, (uint8_t) mo, (uint8_t) dd, (uint8_t) yy);
        return SETUP_FORM_DATE;
    }
    if (strncmp(p, "SG", 2) == 0)
    {
        p += 2;
        if (*p != '+' && *p != '-') return SETUP_FORM_NONE;
        const bool negative = (*p++ == '-');
        int hours = 0;
        if (readDigits(p, 2, &hours) == 0) return SETUP_FORM_NONE;
        seedUtcState(state, negative ? -hours : hours);
        return SETUP_FORM_UTC;
    }
    if (strncmp(p, "St", 2) == 0 || strncmp(p, "Sg", 2) == 0)
    {
        const bool latitude = (p[1] == 't');
        p += 2;
        if (latitude)
        {
            if (*p != '+' && *p != '-') return SETUP_FORM_NONE;  // sign mandatory
            sign = (*p++ == '-') ? -1 : 1;
        }
        else
        {
            sign = 1;
            if (*p == '+' || *p == '-') sign = (*p++ == '-') ? -1 : 1;
        }
        int degrees = 0, minutes = 0;
        const int degreeDigits = latitude ? 2 : 3;
        const int n = readDigits(p, degreeDigits, &degrees);
        if (n == 0) return SETUP_FORM_NONE;
        p += n;
        if (*p != '*' && *p != ':') return SETUP_FORM_NONE;
        p++;
        if (readDigits(p, 2, &minutes) == 0) return SETUP_FORM_NONE;
        if (latitude)
        {
            seedLatState(state, (uint8_t) degrees, (uint8_t) minutes, sign < 0);
            return SETUP_FORM_LAT;
        }
        if (degrees >= 360 || minutes >= 60) return SETUP_FORM_NONE;  // a full circle: the mount rejects it
        seedLonState(state, (uint8_t) degrees, (uint8_t) minutes, sign < 0);
        return SETUP_FORM_LON;
    }
    return SETUP_FORM_NONE;
}

// True when firing this id should also drop the user back to the idle
// screen: actions that start a motion or end a session (slew, park,
// unpark, home, autohome, HA store, stop-all). Settings and the confirm
// screens' "No" keep the menu open.
inline bool menuActionClosesMenu(uint16_t id)
{
    switch (id)
    {
        case ID_GOTO_OBJECT:
        case ID_TARGET_SLEW:
        case ID_GOTO_HOME_YES:
        case ID_GOTO_PARK_YES:
        case ID_GOTO_UNPARK:
        case ID_ALIGN_AUTOHOME_RA_YES:
        case ID_ALIGN_AUTOHOME_DEC_YES:
        case ID_SETUP_HA_STORE:
        case ID_STOP_ALL:
            return true;
        default:
            return false;
    }
}

// Splits a menu activity payload of the form "id|value" (the OledMenu
// activity callback format) into its numeric id and the value part (which
// may be empty). Returns false for malformed payloads.
inline bool parseMenuPayload(const char* payload, uint16_t* id, const char** value)
{
    if (payload == nullptr || id == nullptr || value == nullptr)
    {
        return false;
    }
    const char* pipe = strchr(payload, '|');
    if (pipe == nullptr || pipe == payload)
    {
        return false;
    }
    for (const char* p = payload; p < pipe; p++)
    {
        if (*p < '0' || *p > '9')
        {
            return false;
        }
    }
    long parsed = atol(payload);  // stops at '|'
    if (parsed < 0 || parsed > 65535)
    {
        return false;
    }
    *id = (uint16_t) parsed;
    *value = pipe + 1;
    return true;
}
