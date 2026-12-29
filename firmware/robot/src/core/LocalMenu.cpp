#include "LocalMenu.h"
#include "RobotController.h"
#include <Arduino.h>
#include <string.h>

#include "../blocks/blocks.h"
#include "../blocks/face.h"
#include "../games/missions/Progression.h"

// Home screen: one icon at a time, joystick left / right, stick press = select, B = back.
static const char *MAIN_MENU_ITEMS[] = {
    "Games",
    "Free Ride",
    "Block Coding",
    "Card Coding"};
static const uint8_t MAIN_MENU_ICONS[] = {homeicon::GAMES, homeicon::FREE_RIDE, homeicon::MY_PROGRAMS,
                                          homeicon::CARD_CODING};
static const uint8_t MAIN_MENU_COUNT = 4;

struct GameEntry { const char* label; mission::MissionId id; };
static constexpr GameEntry GAME_ENTRIES[] = {
    {"1.1 Zoom Zoom", mission::MissionId::M1_1},
    {"1.2 Go & Stop", mission::MissionId::M1_2},
    {"1.3 Park in Garage", mission::MissionId::M1_3},
    {"1.4 Special Delivery", mission::MissionId::M1_4},
    {"2.1 Dance Party", mission::MissionId::M2_1}, // Adventure 2 (Card Magic) runs in Blocks mode
    {"2.2 Mix It Up", mission::MissionId::M2_2},
    {"2.3 Find the Cake", mission::MissionId::M2_3},
    {"2.4 Guess Where!", mission::MissionId::M2_4},
    {"2.5 Catch the Star", mission::MissionId::M2_5},
    {"2.6 Dodge the Rock", mission::MissionId::M2_6},
    {"3.1 Peekaboo!", mission::MissionId::M3_1}, // Adventure 3 (Bat Ears) runs in Blocks mode too
    {"3.2 Freeze!", mission::MissionId::M3_2},
    {"3.3 Teach to Stop", mission::MissionId::M3_3},
    {"3.4 Silly Rules", mission::MissionId::M3_4},
    {"3.5 Treasure Guard", mission::MissionId::M3_5},
    {"4.1 Follow the Line", mission::MissionId::M4_1}, // Adventure 4 (Road Runner) runs in Blocks mode too
    {"4.2 Round and Round", mission::MissionId::M4_2},
    {"4.3 Build a Road", mission::MissionId::M4_3},
    {"4.4 Road Repair", mission::MissionId::M4_4},
    {"4.5 Too Fast!", mission::MissionId::M4_5},
    {"4.6 Twisty Turn", mission::MissionId::M4_6},
    {"4.7 My Road Trip", mission::MissionId::M4_7}
};
static constexpr uint8_t GAME_ENTRY_COUNT = sizeof GAME_ENTRIES / sizeof GAME_ENTRIES[0];

static uint8_t entryIndexOf(mission::MissionId id)
{
    for (uint8_t i = 0; i < GAME_ENTRY_COUNT; i++)
        if (GAME_ENTRIES[i].id == id) return i;
    return 0;
}

static constexpr uint8_t ADVENTURE_COUNT = 4;

// The first mission of an adventure (its lock is the adventure's lock).
static mission::MissionId firstMissionOf(uint8_t adventure)
{
    switch (adventure)
    {
    case 2: return mission::MissionId::M2_1;
    case 3: return mission::MissionId::M3_1;
    case 4: return mission::MissionId::M4_1;
    default: return mission::MissionId::M1_1;
    }
}

static uint8_t adventureEntries(uint8_t adventure)
{
    uint8_t n = 0;
    for (uint8_t i = 0; i < GAME_ENTRY_COUNT; i++)
        if (mission::progression::adventureOf(GAME_ENTRIES[i].id) == adventure) n++;
    return n;
}

static const unsigned long HOME_MENU_TIMEOUT_MS = 15000; // back to the eyes after this without input
static const unsigned long MISSION_NOTICE_MS = 2500;
static const uint8_t EYES_NEUTRAL = 0;                   // = elx::enums::face::NEUTRAL

void LocalMenu::begin(DisplayController *display, RobotController *controller)
{
    pDisplay = display;
    pRobotController = controller;
    reset();
}

void LocalMenu::reset()
{
    currentScreen = MenuScreen::MAIN_MENU;
    selectedIndex = 0;
}

bool LocalMenu::missionsOn() const
{
    return pRobotController && pRobotController->missionsAvailable();
}

uint8_t LocalMenu::gameCount() const
{
    return missionsOn() ? adventureEntries(currentAdventure) : 1;
}

uint8_t LocalMenu::entryIndex(uint8_t shown) const
{
    uint8_t n = 0;
    for (uint8_t i = 0; i < GAME_ENTRY_COUNT; i++)
        if (mission::progression::adventureOf(GAME_ENTRIES[i].id) == currentAdventure && n++ == shown) return i;
    return 0;
}

// Locks follow the engine's rule (Progression.h): a mission opens once every earlier mission has a
// star, so Adventure 2 opens after all of Adventure 1 and Adventure 3 after all of Adventure 2. The runner checks again when a mission starts.
bool LocalMenu::missionUnlocked(uint8_t entry) const
{
    uint8_t best[mission::MISSION_COUNT] = {};
    return pRobotController && pRobotController->missionProgress(best) &&
           mission::progression::unlocked(GAME_ENTRIES[entry].id, best);
}

bool LocalMenu::inMenuScreens() const
{
    return currentScreen == MenuScreen::MAIN_MENU || currentScreen == MenuScreen::ADVENTURE_SELECT ||
           currentScreen == MenuScreen::GAME_SELECT;
}

void LocalMenu::wake()
{
    lastInputMs = millis();
    if (!menuVisible)
    {
        menuVisible = true;
        dirty = true;
    }
}

void LocalMenu::setFaceOwner(bool on)
{
    // Blocks mode switches the face on and off by itself while this code is not running,
    // so check the real state (a stale "owned" left the screen frozen on the Blocks list).
    if (faceOwned && !face.isActive())
        faceOwned = false;
    if (on == faceOwned)
        return;
    face.setActive(on);
    faceOwned = on;
    shownEyes = 0xFF;
    dirty = true;
}

void LocalMenu::greetProfile(const char* name)
{
    if (!name || !name[0]) return;
    setFaceOwner(true);
    face.greeting(name);
    greetingStarted = millis();
    greetingDuration = strlen(name) > 15 ? 9000 : 2500;
    shownEyes = 0xFF;
    dirty = true;
}

void LocalMenu::profileSwitchFailed()
{
    setFaceOwner(true);
    face.message("Can't switch", "Try the card again");
    greetingStarted = millis();
    greetingDuration = 2500;
    shownEyes = 0xFF;
    dirty = true;
}

void LocalMenu::showMissionNotice(const char* title, const char* detail)
{
    if (currentScreen == MenuScreen::GAME_ACTIVE)
        currentScreen = MenuScreen::GAME_SELECT;
    setFaceOwner(true);
    face.message(title, detail);
    missionNoticeStarted = millis();
    showingMissionNotice = true;
    shownEyes = 0xFF;
    dirty = true;
}

void LocalMenu::update(bool batteryLow, bool remoteConnected, bool pairing, bool blush)
{
    const TopLevelState mode = pRobotController ? pRobotController->getState().mode : TopLevelState::IDLE;
    if (pairing || mode != TopLevelState::IDLE) greetingDuration = 0;
    if (pairing || mode != TopLevelState::IDLE || (pRobotController && pRobotController->profileSwitching()))
        showingMissionNotice = false;
    if (pairing)
    {
        showingProfileSwitch = false;
        setFaceOwner(false); // the pairing screen draws directly
        return;
    }
    if (pRobotController && pRobotController->profileSwitching())
    {
        if (!showingProfileSwitch)
        {
            setFaceOwner(true);
            face.message("Switching", "Please wait");
            showingProfileSwitch = true;
            showingSlowProfileSwitch = false;
            switchMessageStarted = millis();
            shownEyes = 0xFF;
            dirty = true;
        }
        if (!showingSlowProfileSwitch && millis() - switchMessageStarted >= 5000)
        {
            face.message("Still saving", "Robot is stopped");
            showingSlowProfileSwitch = true;
        }
        return;
    }
    showingProfileSwitch = false;
    if (mode == TopLevelState::BLOCKS)
    {
        faceOwned = false; // the block engine owns the face (and gives it back when it leaves)
        return;
    }
    if (mode == TopLevelState::GAME)
    {
        setFaceOwner(true); // the mission host draws its reactions through the face engine
        shownEyes = 0xFF;   // the eyes and menu are redrawn when the robot is idle again
        dirty = true;
        return;
    }
    if (mode == TopLevelState::RC)
    {
        // Free Ride, also when the app started it: the remote shows this screen, it does not navigate
        setFaceOwner(false);
        currentScreen = MenuScreen::FREE_RIDE_ACTIVE;
        drawFreeRideScreen(batteryLow);
        return;
    }

    // ---- robot idle: home screen
    const unsigned long now = millis();
    if (greetingDuration && now - greetingStarted < greetingDuration) return;
    greetingDuration = 0;
    if (showingMissionNotice)
    {
        if (now - missionNoticeStarted < MISSION_NOTICE_MS) return;
        showingMissionNotice = false;
        lastInputMs = now;
    }
    if (!inMenuScreens())
    { // a game / Free Ride just ended: come back to its menu
        const bool fromGame = currentScreen != MenuScreen::FREE_RIDE_ACTIVE;
        currentScreen = fromGame ? MenuScreen::GAME_SELECT : MenuScreen::MAIN_MENU;
        selectedIndex = 0;
        menuVisible = remoteConnected;
        lastInputMs = now;
        dirty = true;
    }
    if (menuVisible && (blush || !remoteConnected || now - lastInputMs > HOME_MENU_TIMEOUT_MS))
    {
        menuVisible = false;
        reset();
    }
    setFaceOwner(true);
    if (menuVisible)
    {
        if (dirty)
        {
            dirty = false;
            shownEyes = 0xFF;
            drawCarousel();
        }
        return;
    }
    (void)batteryLow; // the eyes stay normal: the low-battery beep and the app show the battery
    const uint8_t eyes = blush ? (uint8_t)FACE_BLUSH : EYES_NEUTRAL; // blushing while petted
    if (eyes != shownEyes)
    {
        shownEyes = eyes;
        dirty = true; // the carousel must be redrawn when it comes back
        face.idleEyes(eyes);
    }
}

void LocalMenu::drawCarousel()
{
    switch (currentScreen)
    {
    case MenuScreen::MAIN_MENU:
        face.carousel("Elxie", MAIN_MENU_ICONS[selectedIndex], MAIN_MENU_ITEMS[selectedIndex], selectedIndex,
                      MAIN_MENU_COUNT);
        break;
    case MenuScreen::ADVENTURE_SELECT:
        if (!missionsOn())
        {
            face.carousel("Games", homeicon::GAMES, "Select a profile", 0, 1);
            break;
        }
        {
            const uint8_t adventure = (uint8_t)(selectedIndex % ADVENTURE_COUNT + 1);
            snprintf(gameLabel, sizeof gameLabel, "Adventure %u%s", (unsigned)adventure,
                     adventure > 1 && !missionUnlocked(entryIndexOf(firstMissionOf(adventure))) ? " (locked)" : "");
            face.carousel("Games", homeicon::GAMES, gameLabel, selectedIndex % ADVENTURE_COUNT, ADVENTURE_COUNT);
        }
        break;
    case MenuScreen::GAME_SELECT:
        if (!missionsOn())
        {
            face.carousel("Games", homeicon::GAMES, "Select a profile", 0, 1);
            break;
        }
        {
            const uint8_t e = entryIndex(selectedIndex % gameCount());
            uint8_t best[mission::MISSION_COUNT] = {};
            const bool have = pRobotController && pRobotController->missionProgress(best);
            const uint8_t stars = have ? best[(uint8_t)GAME_ENTRIES[e].id - 1] : 0;
            if (have && !mission::progression::unlocked(GAME_ENTRIES[e].id, best))
                snprintf(gameLabel, sizeof gameLabel, "%s (locked)", GAME_ENTRIES[e].label);
            else
                snprintf(gameLabel, sizeof gameLabel, "%s %.*s", GAME_ENTRIES[e].label, (int)(stars > 3 ? 3 : stars), "***");
            char title[16];
            snprintf(title, sizeof title, "Adventure %u", (unsigned)currentAdventure);
            face.carousel(title, homeicon::GAMES, gameLabel,
                          selectedIndex % gameCount(), gameCount());
        }
        break;
    default:
        break;
    }
}

void LocalMenu::handleInput(const InputEvent &event)
{
    if (showingMissionNotice || event.source != InputSource::ESP_NOW)
        return;

    // Home screen: the first remote input only wakes the menu from the eyes.
    if (inMenuScreens())
    {
        const bool joyMoved = event.type == InputEventType::JOYSTICK &&
                              (abs(event.data.joystick.x) > 80 || abs(event.data.joystick.y) > 80);
        const bool pressed = event.type == InputEventType::ACTION_SELECT || event.type == InputEventType::BACK ||
                             (event.type == InputEventType::BUTTON && event.data.button.pressed);
        if (!menuVisible || greetingDuration)
        {
            if (joyMoved || pressed)
            {
                greetingDuration = 0; // the remote ends a greeting early; this input only opens the menu
                dirty = true;
                wake();
                navLatched = joyMoved; // this push must not also move the menu
            }
            return;
        }
        if (joyMoved || pressed)
            lastInputMs = millis();
    }

    // Handle double-press on btn2 (BACK) to exit Free Ride or Game Mode
    if (event.type == InputEventType::BACK)
    {
        unsigned long now = millis();
        if (now - lastBtn2ClickMs < 400)
        {
            // Double press detected! Exit active Free Ride or Game Mode to Main Menu
            if (currentScreen == MenuScreen::FREE_RIDE_ACTIVE || currentScreen == MenuScreen::GAME_ACTIVE)
            {
                currentScreen = MenuScreen::MAIN_MENU;
                selectedIndex = 0;
                if (pRobotController)
                {
                    RobotCommand cmd;
                    cmd.type = CommandType::EXIT_RC;
                    cmd.source = InputSource::ESP_NOW;
                    pRobotController->handleCommand(cmd);

                    RobotCommand abortCmd;
                    abortCmd.type = CommandType::ABORT_GAME;
                    abortCmd.source = InputSource::ESP_NOW;
                    pRobotController->handleCommand(abortCmd);
                }
                lastBtn2ClickMs = 0;
                return;
            }
        }
        lastBtn2ClickMs = now;

        // Single press BACK handling
        if (currentScreen != MenuScreen::FREE_RIDE_ACTIVE && currentScreen != MenuScreen::GAME_ACTIVE)
        {
            goBack();
        }
        return;
    }

    // Handle sw (ACTION_SELECT / Joystick Centre Button) for selection
    if (event.type == InputEventType::ACTION_SELECT)
    {
        selectCurrentItem();
        return;
    }

    // Handle btn1 (BUTTON buttonId=1) in Free Ride Mode to illuminate random LED colors
    if (event.type == InputEventType::BUTTON && event.data.button.buttonId == 1 && event.data.button.pressed)
    {
        if (currentScreen == MenuScreen::FREE_RIDE_ACTIVE && pRobotController)
        {
            static const uint8_t COLORS[][3] = {
                {255, 0, 0},    // Red
                {0, 255, 0},    // Green
                {0, 0, 255},    // Blue
                {255, 255, 0},  // Yellow
                {255, 0, 255},  // Purple
                {0, 255, 255},  // Cyan
                {255, 128, 0},  // Orange
                {255, 255, 255} // White
            };
            static uint8_t colorIdx = 0;
            colorIdx = (colorIdx + 1) % 8;

            RobotCommand cmd;
            cmd.type = CommandType::SET_LED_COLOR;
            cmd.source = InputSource::ESP_NOW;
            cmd.led.r = COLORS[colorIdx][0];
            cmd.led.g = COLORS[colorIdx][1];
            cmd.led.b = COLORS[colorIdx][2];
            pRobotController->handleCommand(cmd);
        }
        return;
    }

    // Joystick LEFT / RIGHT steps through the icons (wraps around); centre it between steps.
    if (event.type == InputEventType::JOYSTICK && inMenuScreens())
    {
        const int16_t x = event.data.joystick.x;
        const uint8_t count = currentScreen == MenuScreen::MAIN_MENU        ? MAIN_MENU_COUNT
                              : currentScreen == MenuScreen::ADVENTURE_SELECT ? (uint8_t)(missionsOn() ? ADVENTURE_COUNT : 1)
                                                                              : gameCount();
        if (!navLatched && (x > 80 || x < -80))
        {
            navLatched = true;
            selectedIndex = (uint8_t)((selectedIndex + count + (x > 0 ? 1 : -1)) % count);
            dirty = true;
        }
        else if (abs(x) <= 40)
        {
            navLatched = false;
        }
    }
}

void LocalMenu::selectCurrentItem()
{
    dirty = true;
    switch (currentScreen)
    {
    case MenuScreen::MAIN_MENU:
        if (selectedIndex == 0)
        { // Games: choose the adventure first
            currentScreen = MenuScreen::ADVENTURE_SELECT;
            selectedIndex = 0;
        }
        else if (selectedIndex == 2)
        { // Block Coding: the block engine's list of saved programs (remote B comes back)
            blocks::openPrograms();
        }
        else if (selectedIndex == 3)
        { // Card Coding: build a program with the code cards (remote B comes back)
            blocks::openCardCoding();
        }
        else if (selectedIndex == 1)
        { // Free Ride Mode
            currentScreen = MenuScreen::FREE_RIDE_ACTIVE;
            if (pRobotController)
            {
                RobotCommand cmd;
                cmd.type = CommandType::START_RC;
                cmd.source = InputSource::ESP_NOW;
                pRobotController->handleCommand(cmd);
            }
        }
        break;

    case MenuScreen::ADVENTURE_SELECT:
        if (missionsOn())
        {
            const uint8_t adventure = (uint8_t)(selectedIndex % ADVENTURE_COUNT + 1);
            if (adventure > 1 && !missionUnlocked(entryIndexOf(firstMissionOf(adventure))))
            {
                char prev[24];
                snprintf(prev, sizeof prev, "finish Adventure %u", (unsigned)(adventure - 1));
                showMissionNotice("Locked", prev);
                break;
            }
            currentAdventure = adventure;
            currentScreen = MenuScreen::GAME_SELECT;
            selectedIndex = 0;
        }
        break;

    case MenuScreen::GAME_SELECT:
        if (missionsOn())
        {
            const uint8_t e = entryIndex(selectedIndex % gameCount());
            if (!missionUnlocked(e))
            {
                showMissionNotice("Locked", "finish earlier missions");
                break;
            }
            if (mission::progression::adventureOf(GAME_ENTRIES[e].id) == 2)
            { // Card Magic: cards and grid steps run in Blocks mode (remote B comes back here)
                currentScreen = MenuScreen::GAME_ACTIVE;
                blocks::openCardMagic(static_cast<uint8_t>(GAME_ENTRIES[e].id));
                break;
            }
            if (mission::progression::adventureOf(GAME_ENTRIES[e].id) == 3)
            { // Bat Ears: ELXIE drives by itself, in Blocks mode (remote B comes back here)
                currentScreen = MenuScreen::GAME_ACTIVE;
                blocks::openBatEars(static_cast<uint8_t>(GAME_ENTRIES[e].id));
                break;
            }
            if (mission::progression::adventureOf(GAME_ENTRIES[e].id) == 4)
            { // Road Runner: ELXIE follows the road by itself, in Blocks mode (remote B comes back here)
                currentScreen = MenuScreen::GAME_ACTIVE;
                blocks::openRoadRunner(static_cast<uint8_t>(GAME_ENTRIES[e].id));
                break;
            }
            RobotCommand cmd;
            cmd.type = CommandType::START_MISSION;
            cmd.source = InputSource::ESP_NOW;
            cmd.mission.id = static_cast<uint8_t>(GAME_ENTRIES[e].id);
            pRobotController->handleCommand(cmd);
            if (pRobotController->getState().mode == TopLevelState::GAME)
                currentScreen = MenuScreen::GAME_ACTIVE;
        }
        break;

    default:
        break;
    }
}

void LocalMenu::goBack()
{
    dirty = true;
    switch (currentScreen)
    {
    case MenuScreen::MAIN_MENU: // B on the main menu: back to the eyes
        menuVisible = false;
        break;

    case MenuScreen::GAME_SELECT: // back to the adventures
        currentScreen = MenuScreen::ADVENTURE_SELECT;
        selectedIndex = (uint8_t)(currentAdventure - 1);
        break;

    case MenuScreen::ADVENTURE_SELECT:
    case MenuScreen::FREE_RIDE_ACTIVE:
        currentScreen = MenuScreen::MAIN_MENU;
        selectedIndex = 0;
        if (pRobotController)
        {
            RobotCommand cmd;
            cmd.type = CommandType::EXIT_RC;
            cmd.source = InputSource::ESP_NOW;
            pRobotController->handleCommand(cmd);
        }
        break;

    case MenuScreen::GAME_ACTIVE:
        currentScreen = MenuScreen::GAME_SELECT;
        if (pRobotController)
        {
            RobotCommand cmd;
            cmd.type = CommandType::ABORT_GAME;
            cmd.source = InputSource::ESP_NOW;
            pRobotController->handleCommand(cmd);
        }
        break;

    default:
        break;
    }
}

void LocalMenu::drawFreeRideScreen(bool batteryLow)
{
    if (!pDisplay || !pDisplay->isPresent())
        return;
    const unsigned long now = millis();
    if (now - lastFreeRideDraw < 250) // keep the I2C bus free for the sensors
        return;
    lastFreeRideDraw = now;

    Adafruit_SSD1306 &display = pDisplay->getDisplay();
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(8, 20);
    display.setTextSize(2);
    display.println("FREE RIDE");
    display.setTextSize(1);
    display.setCursor(18, 45);
    display.println("Mode Active");
    pDisplay->drawBatteryOverlay(batteryLow);
    display.display();
}
