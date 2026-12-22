#ifndef LOCAL_MENU_H
#define LOCAL_MENU_H

#include "../core/RobotTypes.h"
#include "../core/InputEvent.h"
#include "../hardware/DisplayController.h"

class RobotController; // Forward declaration

enum class MenuScreen : uint8_t
{
    MAIN_MENU = 0,
    ADVENTURE_SELECT, // Games: Adventure 1 / Adventure 2
    GAME_SELECT,      // the missions of one adventure
    FREE_RIDE_ACTIVE,
    GAME_ACTIVE
};

class LocalMenu
{
public:
    void begin(DisplayController *display, RobotController *controller);
    // Every loop (not in Blocks mode). Robot idle: eyes, or the icon menu once the remote is
    // used (back to the eyes after HOME_MENU_TIMEOUT_MS without input). Free Ride: its screen.
    void update(bool batteryLow, bool remoteConnected, bool pairing, bool blush = false);
    void handleInput(const InputEvent &event);
    void reset();
    void greetProfile(const char* name);
    void profileSwitchFailed();
    void showMissionNotice(const char* title, const char* detail);

    MenuScreen getScreen() const { return currentScreen; }

private:
    void drawFreeRideScreen(bool batteryLow);
    void drawCarousel();
    void setFaceOwner(bool on);
    bool inMenuScreens() const;
    bool missionsOn() const;
    uint8_t gameCount() const;
    uint8_t entryIndex(uint8_t shown) const; // GAME_ENTRIES index of the shown mission
    bool missionUnlocked(uint8_t entry) const;
    void wake();
    void selectCurrentItem();
    void goBack();

    DisplayController *pDisplay = nullptr;
    RobotController *pRobotController = nullptr;

    MenuScreen currentScreen = MenuScreen::MAIN_MENU;
    uint8_t selectedIndex = 0;
    uint8_t currentAdventure = 1;      // GAME_SELECT shows this adventure's missions
    char gameLabel[32] = {};
    unsigned long lastBtn2ClickMs = 0;
    bool menuVisible = false;          // icon menu shown (else the eyes)
    unsigned long lastInputMs = 0;
    bool navLatched = false;           // joystick must return to the middle between steps
    bool dirty = true;                 // carousel needs redrawing
    bool faceOwned = false;            // the face engine draws the screen (robot idle)
    uint8_t shownEyes = 0xFF;          // expression shown last (0xFF = none)
    unsigned long lastFreeRideDraw = 0;
    unsigned long greetingStarted = 0;
    unsigned long greetingDuration = 0;
    unsigned long missionNoticeStarted = 0;
    bool showingMissionNotice = false;
    bool showingProfileSwitch = false;
    bool showingSlowProfileSwitch = false;
    unsigned long switchMessageStarted = 0;
};

#endif // LOCAL_MENU_H
