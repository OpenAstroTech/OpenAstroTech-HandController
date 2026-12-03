#include <Arduino.h>
#include <WString.h>

#include "configuration.hpp"
#include "MessageJob.hpp"
#include "Controller.hpp"
#include "JobPipeline.hpp"
#include "InputDevice.hpp"
#if INFO_DISPLAY == 1
#include "SSD1306_128x64_Display.hpp"
#include "CoordinateGlyphs.hpp"
#include "MenuCommands.hpp"
#include "MenuDefinition.hpp"
#include "JogController.hpp"
#include "JogInputAdapter.hpp"
#include "StatusRefresher.hpp"
#include "Menu/MenuNavigator.hpp"
#include "Menu/MenuParser.hpp"
#include "Menu/RotaryEncoderInput.hpp"
#include "Version.h"
#endif
#include "Serial.hpp"
#include "SerialUSBHost.hpp"

// USBHost is defined in usbh_helper.h
#include "usbh_helper.h"

#define SERIAL_BAUDRATE 19200

Adafruit_USBH_CDC SerialHost;
tusb_desc_device_t desc_device;

JobQueue jobQueue;

ISerial* mountSerial = new SerialUsbHost(&SerialHost);
// On-device input is the menu's rotary encoder; the controller has no input
// device of its own (yet).
IInputDevice* device = new NullInputDevice();
Controller* controller = new Controller(device);
JobPipeline* pipeline = new JobPipeline(mountSerial, controller);

#if INFO_DISPLAY == 1
SDD1306OLED128x64* lcd = nullptr;
RotaryEncoder* rotaryInput = nullptr;
MenuNavigator* menuNav = nullptr;
Menu* menuRoot = nullptr;
// The Target form and the Setup menu (found by id after each menu build)
// and the menu the navigator showed on the previous pass: entering the
// Target form seeds it from the scope unless it holds un-slewned edits
// (TargetState::edited); while the Setup menu is shown its HA editors
// follow the mount's hour angle (SetupState::haEdited).
static Menu* targetMenu = nullptr;
static Menu* setupMenu = nullptr;
static Menu* lastCurrentMenu = nullptr;
// The editor forms collect their values on-device until Slew or a Store
// composes them into commands (the mount never receives a blind value).
static TargetState menuTargetState;
static SetupState menuSetupState;
// The Setup menu's polls. While Setup is shown one command goes out per
// SETUP_POLL_MS, round robin, so the pipeline sees one job a second rather
// than four; entering the menu sends all four at once for a fresh
// snapshot. Each fresh reply is applied to its form's editors unless the
// user has edited that form (kept until its Store action).
static const struct SetupPoll
{
    const char* command;
    const char* key;         // Controller::cachePollReply key
    uint8_t form;            // SetupForm bit
    uint16_t editorId;       // the form's single editor item id
} SETUP_POLLS[] = {
    {":XGH#", "GH", SETUP_FORM_HA,   ID_SETUP_HA},
    {":GL#",  "GL", SETUP_FORM_TIME, ID_SETUP_TIME},
    {":GC#",  "GC", SETUP_FORM_DATE, ID_SETUP_DATE},
    {":GG#",  "GG", SETUP_FORM_UTC,  ID_SETUP_UTC},
    {":Gt#",  "Gt", SETUP_FORM_LAT,  ID_SETUP_LAT},
    {":Gg#",  "Gg", SETUP_FORM_LON,  ID_SETUP_LON},
};
static const int SETUP_POLL_COUNT = sizeof(SETUP_POLLS) / sizeof(SETUP_POLLS[0]);
static const unsigned long SETUP_POLL_MS = 1000;
static int setupPollIndex = 0;
static unsigned long lastPollRequestAt = 0;
static long lastPollSyncAt[SETUP_POLL_COUNT] = {0, 0, 0, 0, 0, 0};
// Setup forms whose values arrived from the PC-to-mount stream since the
// editors were last pushed from the state (bit mask of SetupForm).
static uint8_t setupFormsFromStream = 0;

// The PC-to-mount stream: remember what a client pushed (:St :Sg :SL :SC
// :SG) for the Setup menu. The state is updated here and now; the editors
// catch up when the Setup menu is shown.
class SetupStreamObserver : public ClientCommandObserver
{
public:
    void onClientCommand(const String& command) override
    {
        setupFormsFromStream |= applyClientSetupCommand(command.c_str(), &menuSetupState);
    }
};
static SetupStreamObserver setupStreamObserver;
StatusRefresher statusRefresher(controller);
bool waitForSelectRelease = false;
long lastRender = 0;


// Jog mode: the dial is a speed throttle (JogController), the encoder is
// adapted to the narrow input surface the state machine needs
// (JogInputAdapter.hpp, host-tested).
static JogController jog;
static RotaryAsJogInput<RotaryEncoder> rotaryAsJog;

// Opens the menu and draws it at once. MenuNavigator::update() only reports
// a redraw when input moved something, so without this the screen would keep
// showing the previous content (status screen, or the jog screen after the
// exit long-press) until the dial turned - which read as "jog won't exit".
static void enqueueCommand(const char* command);
static bool pushSetupEditors(uint8_t forms);

// Seeds the Target editors and the pending target from the scope's cached
// position. False - and nothing changed - when no :GX# reply is cached yet
// (no mount): the form keeps whatever it shows.
static bool seedTargetFromScope()
{
    SkyCoordinate here;
    if (!parseGxPosition(controller->getLastGX().c_str(), &here))
    {
        return false;
    }
    seedTargetState(&menuTargetState, here);
    char buf[24];
    static const uint16_t TARGET_EDITORS[] = {ID_TARGET_RA, ID_TARGET_DEC};
    for (unsigned i = 0; i < sizeof(TARGET_EDITORS) / sizeof(TARGET_EDITORS[0]); i++)
    {
        if (targetEditorValue(here, TARGET_EDITORS[i], buf, sizeof(buf)))
        {
            menuRoot->setItemValueById(TARGET_EDITORS[i], buf);
        }
    }
    return true;
}

// Call whenever the navigator may have changed menus. Entering the Target
// form seeds it from the scope unless the user has un-slewned edits there;
// entering the Setup menu asks the mount for all four Setup values at
// once. Returns true when a form changed, so the caller redraws.
static bool refreshFormsOnEntry()
{
    Menu* current = menuNav->getCurrentMenu();
    const bool enteredTarget = (current == targetMenu) && (lastCurrentMenu != targetMenu);
    const bool enteredSetup  = (current == setupMenu)  && (lastCurrentMenu != setupMenu);
    lastCurrentMenu = current;
    if (enteredSetup)
    {
        for (int i = 0; i < SETUP_POLL_COUNT; i++)
        {
            enqueueCommand(SETUP_POLLS[i].command);
        }
        lastPollRequestAt = millis();  // the round robin starts a tick later
        // What the stream remembered (or an earlier visit showed) is on
        // screen at once; the polls confirm or refresh it.
        pushSetupEditors(0xFF);
        setupFormsFromStream = 0;
    }
    return enteredTarget && !menuTargetState.edited && seedTargetFromScope();
}

// Applies a form's cached poll reply to its state and editors. Returns
// false - changing nothing - when the reply is missing or malformed, or
// when the values did not move (so an unchanged form never redraws).
static bool applySetupPoll(int i)
{
    const String reply = controller->getPollReply(SETUP_POLLS[i].key);  // by value: c_str() of a temporary would dangle
    const char* text = reply.c_str();
    const SetupState& now = menuSetupState;
    uint8_t h = 0;
    uint8_t m = 0;
    uint8_t s = 0;
    int offset = 0;
    bool changed = false;
    switch (SETUP_POLLS[i].form)
    {
        case SETUP_FORM_HA:
            changed = parseHaReply(text, &h, &m) && (h != now.haHours || m != now.haMinutes);
            if (changed) seedHaState(&menuSetupState, h, m);
            break;
        case SETUP_FORM_TIME:
            changed = parseLocalTimeReply(text, &h, &m, &s)
                      && (h != now.timeHours || m != now.timeMinutes || s != now.timeSeconds);
            if (changed) seedTimeState(&menuSetupState, h, m, s);
            break;
        case SETUP_FORM_DATE:
            changed = parseDateReply(text, &h, &m, &s)
                      && (h != now.dateMonth || m != now.dateDay || s != now.dateYear);
            if (changed) seedDateState(&menuSetupState, h, m, s);
            break;
        case SETUP_FORM_UTC:
            changed = parseUtcOffsetReply(text, &offset) && offset != now.utcOffset;
            if (changed) seedUtcState(&menuSetupState, offset);
            break;
        case SETUP_FORM_LAT:
        {
            bool south = false;
            changed = parseLatReply(text, &h, &m, &south)
                      && (h != now.latDegrees || m != now.latMinutes || south != now.latSouth);
            if (changed) seedLatState(&menuSetupState, h, m, south);
            break;
        }
        case SETUP_FORM_LON:
        {
            bool east = false;
            changed = parseLonReply(text, &h, &m, &east)
                      && (h != now.lonDegrees || m != now.lonMinutes || east != now.lonEast);
            if (changed) seedLonState(&menuSetupState, h, m, east);
            break;
        }
        default:
            break;
    }
    if (!changed)
    {
        return false;
    }
    pushSetupEditors(SETUP_POLLS[i].form);
    return true;
}

// Writes the state's values into the editors of the given forms (a
// SetupForm bit mask); returns true if any editor was written.
static bool pushSetupEditors(uint8_t forms)
{
    bool pushed = false;
    char buf[24];
    for (int i = 0; i < SETUP_POLL_COUNT; i++)
    {
        if ((SETUP_POLLS[i].form & forms) == 0)
        {
            continue;
        }
        if (setupEditorValue(&menuSetupState, SETUP_POLLS[i].editorId, buf, sizeof(buf)))
        {
            menuRoot->setItemValueById(SETUP_POLLS[i].editorId, buf);
            pushed = true;
        }
    }
    return pushed;
}

// While the Setup menu is shown, keep its editors on the mount's values:
// one poll per SETUP_POLL_MS, and each fresh reply is applied to its form
// - unless the user has edited that form (kept until its Store action) or
// is editing anything right now (a redraw would clobber the digit cursor;
// the reply is kept pending and applies when the edit ends). Returns true
// when an editor changed.
static bool syncSetupEditors()
{
    if (menuNav->getCurrentMenu() != setupMenu)
    {
        return false;
    }
    if (millis() - lastPollRequestAt >= SETUP_POLL_MS)
    {
        enqueueCommand(SETUP_POLLS[setupPollIndex].command);
        setupPollIndex = (setupPollIndex + 1) % SETUP_POLL_COUNT;
        lastPollRequestAt = millis();
    }
    bool changed = false;
    // Values a client pushed since the editors were last written.
    if (setupFormsFromStream != 0 && !menuNav->isEditing())
    {
        pushSetupEditors(setupFormsFromStream);
        setupFormsFromStream = 0;
        changed = true;
    }
    for (int i = 0; i < SETUP_POLL_COUNT; i++)
    {
        if (isFormEdited(&menuSetupState, SETUP_POLLS[i].form)
            || controller->getPollReplyTime(SETUP_POLLS[i].key) == lastPollSyncAt[i])
        {
            continue;
        }
        if (menuNav->isEditing())
        {
            continue;
        }
        lastPollSyncAt[i] = controller->getPollReplyTime(SETUP_POLLS[i].key);
        if (applySetupPoll(i))
        {
            changed = true;
        }
    }
    return changed;
}

static void openMenu()
{
    menuNav->setActive(true);
    lastCurrentMenu = nullptr;  // reopening on a form is entering it
    refreshFormsOnEntry();
    lcd->clear();
    menuNav->render();
    lcd->display();
    lastRender = millis();
}

// Draws the menu's current screen without making the navigator live, for
// the moment the jog exit long-press fires: the button is still held, and
// a live navigator would act on it. render() refuses to draw an inactive
// menu, hence the brief activation. openMenu() on release makes it live.
static void previewMenu()
{
    menuNav->setActive(true);
    menuNav->render();
    menuNav->setActive(false);
}

// Hardware profile flow: the :XGM# query retries every 2 s until the mount
// answers (its USB-serial bridge is not ready to answer in the first
// moments after this controller boots), then the menu rebuilds once from
// the reply (MenuDefinition omits the blocks the mount lacks).
static unsigned long lastXGMAttempt = 0;
static unsigned long lastFWVersionAttempt = 0;  // :GVN#, same retry cadence
static const unsigned long XGM_RETRY_MS = 2000;
static bool menuRebuiltFromXGM = false;
// The USB umount callback runs on core1 (USBHost.task()); an Arduino
// String assignment is not atomic, so the callback only raises this flag
// and the core0 loop does the actual profile clear.
static volatile bool xgmProfileCleared = false;

// Idle-screen gestures and screen bookkeeping.
static bool reopenMenuOnRelease = false;  // jog exits back into the menu
static bool jogJustActivated = false;
static char lastJogAxis = ' ';
static unsigned long idlePressStart = 0;
static bool idleStopSent = false;
static long lastGXSyncAt = 0;
static const unsigned long IDLE_STOP_ALL_MS = 750;

static void onMenuActivity(const char* payload);  // forward: used by the builder

// Builds a navigator from the (possibly hardware-gated) menu definition.
// Builders and menus leak by design: the menu is built twice per session at
// most (boot, and the hardware-profile rebuild).
static Menu* findSubmenu(Menu* menu, uint16_t id);

static MenuNavigator* buildMenuNavigator(const char* xgmProfile)
{
    String def = buildMenuDef(xgmProfile);
    DefaultMenuBuilder* builder = new DefaultMenuBuilder();
    if (!MenuParser::parse(def.c_str(), builder)
        || builder->hadError()
        || builder->getRootMenu() == nullptr)
    {
        Serial.println("Menu parse failed.");
        return nullptr;
    }
    builder->getRootMenu()->setOnMenuActivity(onMenuActivity);
    menuRoot = builder->getRootMenu();
    targetMenu = findSubmenu(menuRoot, ID_SUB_TARGET);
    setupMenu = findSubmenu(menuRoot, ID_SUB_SETUP);
    MenuNavigator* nav = new MenuNavigator(menuRoot, rotaryInput, lcd);
    nav->setActive(false);
    return nav;
}

// The submenu an item with this id opens, anywhere in the tree.
static Menu* findSubmenu(Menu* menu, uint16_t id)
{
    if (menu == nullptr)
    {
        return nullptr;
    }
    for (uint8_t i = 0; i < menu->getItemCount(); i++)
    {
        MenuItem* item = menu->getItem(i);
        if (item == nullptr)
        {
            continue;
        }
        if (item->getId() == id)
        {
            return item->getChildMenu();
        }
        Menu* found = findSubmenu(item->getChildMenu(), id);
        if (found != nullptr)
        {
            return found;
        }
    }
    return nullptr;
}

static void enqueueCommand(const char* command)
{
    LOG(DEBUG_JOBS, "Menu -> %s", command);
    jobQueue.enqueue(new MessageJob(command, JobSource::FromController));
}

// A Goto or a Target slew: set the mount's target coordinates, then slew.
// The queue runs one job at a time, so the three commands keep their order.
static void enqueueSlew(const SkyCoordinate* coord)
{
    char buf[20];
    composeSrCommand(coord, buf, sizeof(buf));
    enqueueCommand(buf);
    composeSdCommand(coord, buf, sizeof(buf));
    enqueueCommand(buf);
    enqueueCommand(":MS#");
}

// True when the cached :GX# reply says tracking is running (activity letter
// T is not '-').
static bool gxTrackingOn()
{
    String gx = controller->getLastGX();
    int firstComma = gx.indexOf(',');
    if (firstComma < 0)
    {
        return false;
    }
    String activity = gx.substring(firstComma + 1);
    int secondComma = activity.indexOf(',');
    if (secondComma >= 0)
    {
        activity = activity.substring(0, secondComma);
    }
    return activity.length() > 2 && activity[2] != '-';
}

// Single activity callback from the menu: route "id|value" payloads to
// mount commands through the job pipeline, or handle UI-only items (Exit,
// Jog, confirm "No") here.
static void onMenuActivity(const char* payload)
{
    uint16_t id = 0;
    const char* value = nullptr;
    if (!parseMenuPayload(payload, &id, &value))
    {
        return;
    }

    if (id == ID_MENU_EXIT)
    {
        menuNav->setActive(false);
        waitForSelectRelease = true;
        return;
    }

    // Confirm screens' "No": step back to the parent menu.
    if (id == ID_GOTO_HOME_NO || id == ID_GOTO_PARK_NO
        || id == ID_ALIGN_AUTOHOME_RA_NO || id == ID_ALIGN_AUTOHOME_DEC_NO)
    {
        menuNav->returnToParent();
        return;
    }

    if (id == ID_JOG)
    {
        menuNav->setActive(false);
        jog.setActive(true);
        jogJustActivated = true;
        rotaryAsJog.beginSession();
        enqueueCommand(":XSM1#");  // manual slew mode on for the jog session
        return;
    }

    if (id == ID_TRACKING)
    {
        const char* cmd = trackingToggleToCommand(value);
        if (cmd != nullptr)
        {
            enqueueCommand(cmd);
        }
        return;
    }

    // The Target and Setup editors only update the pending values...
    if (updateTargetState(&menuTargetState, id, value))
    {
        return;
    }
    if (updateSetupState(&menuSetupState, id, value))
    {
        return;
    }

    // ...single commands go straight through; actions that start a motion
    // or end a session close the menu so the idle screen takes over...
    const char* command = menuIdToCommand(id);
    if (command == nullptr && id == ID_FOCUS_RATE)
    {
        command = focusRateOptionToCommand(value);
    }
    if (command != nullptr)
    {
        enqueueCommand(command);
        if (menuActionClosesMenu(id))
        {
            menuNav->setActive(false);
            waitForSelectRelease = true;
        }
        return;
    }

    // ...and the composites build their command sequences.
    char buf[20];
    if (id == ID_TARGET_SLEW)
    {
        SkyCoordinate coord;
        targetCoordinate(&menuTargetState, &coord);
        enqueueSlew(&coord);
        markTargetSlewn(&menuTargetState);  // next entry re-reads the scope
        menuNav->setActive(false);
        waitForSelectRelease = true;
    }
    else if (id == ID_GOTO_OBJECT)
    {
        SkyCoordinate coord;
        if (poiCoordinates(value, &coord))
        {
            enqueueSlew(&coord);
            menuNav->setActive(false);
            waitForSelectRelease = true;
        }
        else
        {
            LOG(DEBUG_JOBS, "Unknown object '%s'", value);
        }
    }
    else if (id == ID_SETUP_HA_STORE)
    {
        composeShCommand(&menuSetupState, buf, sizeof(buf));
        enqueueCommand(buf);
        enqueueCommand(":MT1#");  // ...and start tracking, like the mount's HA store
        markFormStored(&menuSetupState, SETUP_FORM_HA);  // the next poll re-reads the mount
        menuNav->setActive(false);
        waitForSelectRelease = true;
    }
    else if (id == ID_SETUP_DATE_STORE)
    {
        composeScCommand(&menuSetupState, buf, sizeof(buf));
        enqueueCommand(buf);
        markFormStored(&menuSetupState, SETUP_FORM_DATE);  // the next poll re-reads the mount
    }
    else if (id == ID_SETUP_TIME_STORE)
    {
        composeSlCommand(&menuSetupState, buf, sizeof(buf));
        enqueueCommand(buf);
        markFormStored(&menuSetupState, SETUP_FORM_TIME);
    }
    else if (id == ID_SETUP_UTC_STORE)
    {
        composeSgCommand(&menuSetupState, buf, sizeof(buf));
        enqueueCommand(buf);
        markFormStored(&menuSetupState, SETUP_FORM_UTC);
    }
    else if (id == ID_SETUP_LOCATION_STORE)
    {
        composeLatitudeCommand(&menuSetupState, buf, sizeof(buf));
        enqueueCommand(buf);
        composeLongitudeCommand(&menuSetupState, buf, sizeof(buf));
        enqueueCommand(buf);
        markFormStored(&menuSetupState, SETUP_FORM_LAT | SETUP_FORM_LON);
    }
}

// Idle screen while the menu is closed: the mount's own InfoDisplay
// (OpenAstroTracker-Firmware, SSD1306_128x64_Display.cpp) as far as the
// :GX# reply reaches - stepper-state boxes, the status line with its
// bouncing pixel, and the current RA and DEC. The bottom strip shows the
// HC's link state where the mount shows memory/LST/uptime, which are
// mount-local values the HC would have to poll separately.
static void renderStatusScreen()
{
    // :GX# fields: state string, six activity letters (R/D/T/Z/A/F, '-'
    // when idle), RA/DEC/TRK stepper positions, compact current RA and
    // DEC, focus position (empty when not fitted).
    String status = controller->getLastGX();
    status.replace("#", "");
    String fields[8];
    int fieldCount = 0;
    int from       = 0;
    while (fieldCount < 8)
    {
        int to = status.indexOf(',', from);
        if (to == -1)
        {
            to = status.length();
        }
        fields[fieldCount++] = status.substring(from, to);
        if (to == (int) status.length())
        {
            break;
        }
        from = to + 1;
    }

    const bool connected = mountSerial->connected();
    const String& activity = fieldCount > 1 ? fields[1] : String("");
    auto axisActive = [&](int pos)
    {
        return activity.length() > (unsigned) pos && activity[pos] != '-';
    };

    lcd->clear();

    // Stepper-state boxes, filled while the axis runs, laid out at the
    // mount's positions. RA, DEC and TRK are always there; ALT, AZ and FOC
    // only when the hardware profile says the mount has them. The mount
    // shows a GDE box instead of FOC; guiding is not part of the :GX#
    // reply, but the focuser is.
    const StatusBoxes boxes = statusBoxesFor(controller->getLastXGM().c_str());
    lcd->setCurrentFont(Bitmap5x7);
    lcd->drawStateRect("RA", axisActive(0), 0, 15, 0);
    lcd->drawStateRect("DEC", axisActive(1), 16, 21, 0);
    if (boxes.alt)
    {
        lcd->drawStateRect("ALT", axisActive(4), 38, 21, 0);
    }
    if (boxes.az)
    {
        lcd->drawStateRect("AZ", axisActive(3), 60, 16, 0);
    }
    lcd->drawStateRect("TRK", axisActive(2), 77, 23, 0);
    if (boxes.focus)
    {
        lcd->drawStateRect("FOC", axisActive(5), 101, 21, 0);
    }

    // Status line with the bouncing pixel.
    String state = (fieldCount > 0 && fields[0].length() > 0) ? fields[0]
                    : (connected ? String("Waiting") : String("No mount"));
    state.toUpperCase();
    lcd->drawString(4, 14, state.c_str());
    const unsigned long phase = millis() % 1500;
    const int bounce = (phase < 750) ? (int) (phase * 3 / 750) : 3 - (int) ((phase - 750) * 3 / 750);
    lcd->getDisplayDevice()->setPixel(0, 15 - bounce);

    // Current coordinates, in the mount InfoDisplay's own big font
    // (Bitmap7x15) and laid out exactly like its screen: RA at (8,24), DEC
    // at (0,42), with the mount's LCD coordinate formats
    // (%02dh%02dm%02ds / sDD@MM'SS) and its letter remap so the labels and
    // units render as the same custom glyphs. Falls back to the raw field.
    String raField  = (fieldCount > 5 && fields[5].length() > 0) ? fields[5] : String("--");
    String decField = (fieldCount > 6 && fields[6].length() > 0) ? fields[6] : String("--");
    char raFmt[16];
    char decFmt[16];
    if (raField.length() == 6)
    {
        snprintf(raFmt, sizeof(raFmt), "%sh%sm%ss",
                 raField.substring(0, 2).c_str(), raField.substring(2, 4).c_str(), raField.substring(4, 6).c_str());
    }
    else
    {
        snprintf(raFmt, sizeof(raFmt), "%s", raField.c_str());
    }
    if (decField.length() == 7)
    {
        snprintf(decFmt, sizeof(decFmt), "%s@%s'%s\"",
                 decField.substring(0, 3).c_str(), decField.substring(3, 5).c_str(), decField.substring(5, 7).c_str());
    }
    else
    {
        snprintf(decFmt, sizeof(decFmt), "%s", decField.c_str());
    }
    char raText[24];
    char decText[24];
    remapCoordinateGlyphs(raFmt, raText, sizeof(raText));
    remapCoordinateGlyphs(decFmt, decText, sizeof(decText));
    lcd->setCurrentFont(Bitmap7x15);
    lcd->getDisplayDevice()->drawString(8, 24, raText);
    lcd->getDisplayDevice()->drawString(0, 42, decText);

    // Bottom strip (the 3x5 font has no lowercase). Left: the link - the
    // mount's firmware version (:GVN#, e.g. "v1.14.1", uppercased here)
    // once it answered, "MOUNT" while connected but not yet known, "NO
    // MOUNT" otherwise. The HC version is right-aligned so no digit is
    // clipped at the display edge.
    lcd->setCurrentFont(Bitmap3x5);
    OLEDDisplay* dev = lcd->getDisplayDevice();
    String mountLabel = "NO MOUNT";
    if (connected)
    {
        mountLabel = "MOUNT";
        String fw = controller->getLastFWVersion();
        fw.replace("#", "");
        fw.toUpperCase();
        if (fw.length() > 0)
        {
            mountLabel += " " + fw;
        }
    }
    dev->drawString(0, 59, mountLabel.c_str());
    String hcVersion = String("HC ") + VERSION;
    dev->drawString(128 - (int) dev->getStringWidth(hcVersion.c_str()), 59, hcVersion.c_str());

    lcd->display();
}

// The jog screen: which axis the dial moves and how fast each axis runs.
static void renderJogScreen()
{
    lcd->clear();
    char line[30];
    snprintf(line, sizeof(line), "JOG  %s", jog.activeAxis() == 'R' ? "RA" : "DEC");
    lcd->drawString(0, 0, line);
    snprintf(line, sizeof(line), "%s RA  %+.3f deg/s", jog.activeAxis() == 'R' ? ">" : " ", jog.raSpeed());
    lcd->drawString(1, 14, line);
    snprintf(line, sizeof(line), "%s DEC %+.3f deg/s", jog.activeAxis() == 'D' ? ">" : " ", jog.decSpeed());
    lcd->drawString(1, 24, line);
    lcd->setCurrentFont(Bitmap3x5);
    lcd->getDisplayDevice()->drawString(0, 59, "CLICK STOP/TURN  HOLD EXIT");
    lcd->display();
}
#endif

//------------- Core1 -------------//
void setup1() {
    // configure pio-usb: defined in usbh_helper.h
    rp2040_configure_pio_usb();

    // run host stack on controller (rhport) 1
    // Note: For rp2040 pico-pio-usb, calling USBHost.begin() on core1 will have most of the
    // host bit-banging processing works done in core1 to free up core0 for other works
    USBHost.begin(1);

    // Initialize SerialHost
    mountSerial->begin(19200);
}

void loop1() {
    USBHost.task();
}

//------------- Core0 -------------//

void setup()
{
    delay(1000);
    Serial.begin(SERIAL_BAUDRATE);
    Serial.println("OAT-HC booting.");
    for (int i = 0;i < 5;i++)
    {
        delay(100);
        Serial.print(".");
    }
    Serial.println("OAT-HC started.");
    delay(1000);
#if INFO_DISPLAY == 1
    // Created here (not as global objects) so the display and encoder pins
    // are configured after the core is initialized.
    lcd = new SDD1306OLED128x64(DISPLAY_SSD1306_I2C_ADDRESS, SDA, SCL);
    lcd->init();
    Serial.println("Display initialized.");

    initTargetState(&menuTargetState);
    initSetupState(&menuSetupState);

#if ROTARY_ENCODER_INVERT
    rotaryInput = new RotaryEncoder(ROTARY_ENCODER_DT_PIN, ROTARY_ENCODER_CLK_PIN, ROTARY_ENCODER_SW_PIN);
#else
    rotaryInput = new RotaryEncoder(ROTARY_ENCODER_CLK_PIN, ROTARY_ENCODER_DT_PIN, ROTARY_ENCODER_SW_PIN);
#endif
    rotaryAsJog.begin(rotaryInput);
    pipeline->setClientCommandObserver(&setupStreamObserver);  // remember what a client pushes

    // The menu is built before the hardware profile is known: full tree.
    // When the mount answers :XGM#, the loop rebuilds it gated.
    menuNav = buildMenuNavigator(nullptr);
    if (menuNav != nullptr)
    {
        Serial.println("Menu initialized.");
    }
#endif
}

void loop()
{
    // Check if the connected client (ASCOM/OATControl/NINA) has a job for us
    MessageJob* job = processSerialFromClient();
    if (job != nullptr)
    {
        LOG(DEBUG_JOBS, "Received Job: [%s] from client", job->getCommand().c_str());
#if INFO_DISPLAY == 1
        // Client presence drives the status-poll cadence (StatusRefresher).
        statusRefresher.noteClientActivity(millis());
#endif
        jobQueue.enqueue(job);
    }

    // Check if the controller has a job for us
    job = controller->timeslice();
    if (job != nullptr)
    {
        LOG(DEBUG_JOBS, "Received Job: [%s] from controller", job->getCommand().c_str());
        jobQueue.enqueue(job);
    }

    // Process one job against the mount (sends, awaits and routes the reply).
    pipeline->tick(jobQueue);

#if INFO_DISPLAY == 1
    if (menuNav != nullptr)
    {
        // Poll the encoder every loop: its debounce needs frequent samples
        // and the loop is non-blocking.
        rotaryInput->realTimeUpdate();

        // Ask the mount what hardware it has, once per connection, and
        // rebuild the menu from the profile when the reply arrives. The
        // request retries every 2 s until answered: right after this
        // controller boots, the mount's USB-serial bridge is re-enumerating
        // and the first :XGM# can vanish into the 300 ms silence give-up
        // before the mount is ready to answer.
        if (xgmProfileCleared)
        {
            // A mount was unplugged (flag from the core1 umount callback):
            // drop the profile so the query below refetches it, and the
            // firmware version with it.
            xgmProfileCleared = false;
            controller->setLastXGM("");
            controller->setLastFWVersion("");
            lastXGMAttempt = 0;
            lastFWVersionAttempt = 0;
            menuRebuiltFromXGM = false;
        }

        if (mountSerial->connected() && controller->getLastXGM().length() == 0
            && millis() - lastXGMAttempt >= XGM_RETRY_MS)
        {
            lastXGMAttempt = millis();
            enqueueCommand(":XGM#");
        }
        // The mount's firmware version for the idle screen. Wait until :XGM#
        // has answered so we never queue both back-to-back while the mount is
        // still waking up (a late :XGM# reply after the 300 ms silence timeout
        // would otherwise land in :GVN#'s await window).
        if (mountSerial->connected() && controller->getLastXGM().length() > 0
            && controller->getLastFWVersion().length() == 0
            && millis() - lastFWVersionAttempt >= XGM_RETRY_MS)
        {
            lastFWVersionAttempt = millis();
            enqueueCommand(":GVN#");
        }
        // The rebuild waits for a closed menu and jog: swapping the menu
        // out from under the user would drop their position mid-navigation
        // and leave the opening press to arm the idle Stop-all timer.
        if (!menuRebuiltFromXGM && controller->getLastXGM().length() > 0
            && !jog.isActive() && !menuNav->isActive())
        {
            MenuNavigator* rebuilt = buildMenuNavigator(controller->getLastXGM().c_str());
            if (rebuilt != nullptr)
            {
                menuNav = rebuilt;
                Serial.println("Menu rebuilt from hardware profile.");
            }
            menuRebuiltFromXGM = true;  // never retry the parse every loop
        }

        // Keep the Tracking toggle honest while the menu is open.
        if (menuRoot != nullptr && menuNav->isActive() && controller->getLastGXTime() != lastGXSyncAt)
        {
            lastGXSyncAt = controller->getLastGXTime();
            menuRoot->setItemValueById(ID_TRACKING, gxTrackingOn() ? "ON" : "OFF");
        }

        if (jog.isActive())
        {
            // Drain the jog state machine: each returned command goes to
            // the mount in order (NoReply, never queues long).
            bool jogChanged = jogJustActivated;
            const char* cmd;
            while ((cmd = jog.tick(&rotaryAsJog, millis())) != nullptr)
            {
                enqueueCommand(cmd);
                jogChanged = true;
            }
            jogJustActivated = false;

            if (!jog.isActive())
            {
                // The exit long-press: the menu shows at once (drawn, not
                // live - the button is still held) and becomes live on
                // release, at the position it had.
                waitForSelectRelease = true;
                reopenMenuOnRelease = true;
                lcd->clear();
                previewMenu();
                lcd->display();
                lastRender = millis();
            }
            else if (jogChanged || jog.activeAxis() != lastJogAxis)
            {
                renderJogScreen();
                lastJogAxis = jog.activeAxis();
                lastRender = millis();
            }
        }
        else if (menuNav->isActive())
        {
            bool changed = menuNav->update();
            if (refreshFormsOnEntry() || syncSetupEditors())
            {
                changed = true;
            }
            if (changed)
            {
                lcd->clear();
                menuNav->render();
                lcd->display();
                lastRender = millis();
            }
        }
        else
        {
            // Idle: a short press opens the menu, a held press (750 ms) is
            // the Stop Everything gesture.
            const bool selectPressed = rotaryInput->isSelectPressed();
            if (!selectPressed)
            {
                if (waitForSelectRelease)
                {
                    waitForSelectRelease = false;
                }
                if (reopenMenuOnRelease)
                {
                    reopenMenuOnRelease = false;
                    openMenu();
                }
                else if (idlePressStart != 0 && !idleStopSent)
                {
                    openMenu();
                }
                idlePressStart = 0;
                idleStopSent = false;
            }
            else if (!waitForSelectRelease)
            {
                if (idlePressStart == 0)
                {
                    idlePressStart = millis();
                }
                else if (!idleStopSent && millis() - idlePressStart >= IDLE_STOP_ALL_MS)
                {
                    enqueueCommand(":Q#");
                    idleStopSent = true;
                }
            }

            // The screen does not change under a press that closed something
            // (waitForSelectRelease): between the jog exit and the release
            // this repaint would flash the idle screen over the menu.
            if (!menuNav->isActive() && !waitForSelectRelease && lastRender + 250 < millis())
            {
                // Keep the idle status screen fresh: piggyback on client
                // :GX# pass-throughs and only send our own poll when none
                // has been seen for 2 s. While jog is active the menu branch
                // above runs instead, so the refresher pause comes free.
                if (mountSerial->connected() && statusRefresher.shouldRequest(millis()))
                {
                    jobQueue.enqueue(new MessageJob(":GX#", JobSource::FromController));
                }
                renderStatusScreen();
                lastRender = millis();
            }
        }
    }
#endif
}


//--------------------------------------------------------------------+
// TinyUSB Host callbacks
//--------------------------------------------------------------------+
extern "C" {

    // Invoked when a device with CDC interface is mounted
    // idx is index of cdc interface in the internal pool.
    void tuh_cdc_mount_cb(uint8_t idx) {
        // bind SerialHost object to this interface index
        SerialHost.mount(idx);
        LOG(DEBUG_CTRL, "SerialHost is connected to a new CDC device.");
    }

    // Invoked when a device with CDC interface is unmounted
    void tuh_cdc_umount_cb(uint8_t idx) {
        SerialHost.umount(idx);
        LOG(DEBUG_CTRL, "SerialHost is disconnected.");
#if INFO_DISPLAY == 1
        // A different mount may have different hardware: raise the flag so
        // the core0 loop drops the profile (String access must stay on
        // core0; this callback runs inside USBHost.task() on core1) and
        // re-queries :XGM#.
        xgmProfileCleared = true;
#endif
    }

    // Device-level attach/detach logging: shows whether a device enumerates
    // on the host port at all, independent of any class driver binding.
    void tuh_mount_cb(uint8_t daddr) {
        uint16_t vid, pid;
        if (tuh_vid_pid_get(daddr, &vid, &pid)) {
            LOG(DEBUG_CTRL, "USB device mounted: %04x:%04x", vid, pid);
        } else {
            LOG(DEBUG_CTRL, "USB device mounted (no vid/pid).");
        }
    }

    void tuh_umount_cb(uint8_t daddr) {
        LOG(DEBUG_CTRL, "USB device unmounted: addr %d", daddr);
    }
}
