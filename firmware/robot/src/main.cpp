#ifndef ELXIE_SYNC_FIXTURE
#include <Arduino.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
// Load generated VM enums before the OLED library defines its color macros.
#include "blocks/app.h"
#include "blocks/robot_host.h"
#include "config/BoardConfig.h"
#include "core/RobotTypes.h"
#include "core/RobotState.h"
#include "core/RobotCommand.h"
#include "core/InputEvent.h"
#include "core/RobotController.h"
#include "core/ControllerManager.h"
#include "core/LocalMenu.h"
#include "core/PetMode.h"
#include "core/RemotePairing.h"
#include "games/GameManager.h"
#include "games/MissionHost.h"
#ifdef ELXIE_SIM_PROFILES
#include "games/missions/SimProfiles.h"
#else
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "profiles/MissionStore.h"
#include "profiles/CompanionSync.h"
#include "profiles/ProfileLinkService.h"
#include "profiles/TouchCardInput.h"
#include "blocks/card_reader.h"
#include <esp_system.h>
#include "storage/ProfileBankFiles.h"
#endif

#include "hardware/MotorController.h"
#include "hardware/SensorManager.h"
#include "hardware/LedController.h"
#include "hardware/DisplayController.h"
#include "hardware/BuzzerController.h"
#include "hardware/BatteryManager.h"

#include "communication/BleProtocol.h"
#include "communication/BleManager.h"
#include "communication/ProductProtocol.h"
#include "communication/RobotApi.h"
#include "communication/EspNowProtocol.h"
#include "communication/EspNowManager.h"

#include "blocks/blocks.h"

// Hardware Abstraction Instances
static MotorController motorController;
static SensorManager sensorManager;
static LedController ledController;
static DisplayController displayController;
static BuzzerController buzzerController;
static BatteryManager batteryManager;

// Core Logic Instances
static RobotController robotController;
static ControllerManager controllerManager;
static LocalMenu localMenu;
static PetMode petMode;
static GameManager gameManager;
static MissionHost missionHost;
static bool remoteNeedsNeutral = false;
#ifdef ELXIE_SIM_PROFILES
static mission::SimProfiles simProfiles;
#else
static profile_storage::ProfileBankFiles missionBankFiles;
static profile_storage::ProfileBanks missionBanks(missionBankFiles);
static profile_storage::FlashProgramFiles programFiles;
static profile_storage::ProfilePrograms programStore(missionBanks, programFiles,
                                                      RobotHost::syscallSupported, RobotHost::eventSupported);
// Set only after the physical profile card patterns have been reviewed.
#ifndef ELXIE_PROFILE_CARD_MASK
#define ELXIE_PROFILE_CARD_MASK 0u
#endif
// The development touch input adds the stable Owl/Turtle codes to registration only. Physical
// card reads still need ELXIE_PROFILE_CARD_MASK below, so physical reader behavior is unchanged.
static profile_storage::ProfileRegistration profileRegistration(missionBanks,
    profiles::linkCardMask(ELXIE_PROFILE_CARD_MASK) |
    (profiles::kDevTouchCardsEnabled ? profiles::kTouchCardMask : 0u));
static profiles::MissionStore missionStore(missionBanks, &programStore, &profileRegistration);
static bool profileWorkerReady = false;

static void serviceMissionStorage(void *context)
{
    auto& store = *static_cast<profiles::MissionStore*>(context);
    constexpr uint32_t pollMs = 20;
    for (;;)
    {
        store.service();
        vTaskDelay(pdMS_TO_TICKS(pollMs));
    }
}
#endif

// Communication Instances
static BleManager bleManager;
static EspNowManager &espNowManager = EspNowManager::getInstance();

// Product protocol (contracts/product/): the engine, the robot behind it, and the BLE link it sends on
static BleFrameSink bleSink(bleManager);
static RobotApi robotApi;
static product::Protocol productProtocol;

#ifndef ELXIE_SIM_PROFILES
enum class SwitchPhase { Idle, Settling, Saving };
static SwitchPhase profileSwitch = SwitchPhase::Idle;
static uint8_t switchCard = 0;

static int8_t lastCardEvent = cards::NONE; // the card that went into the slot most recently
static profiles::TouchCardInput touchCards;  // development virtual card; idle unless enabled
static bool devProvisioning = false;
#if defined(ELXIE_DEV_BUILD) && ELXIE_DEV_BUILD
static constexpr bool kDevBuild = true;   // development setup (empty roster, erase-profiles)
#else
static constexpr bool kDevBuild = false;
#endif

// What the companion link flow needs from the card slot and the profile store.
class LinkHostAdapter final : public profiles::LinkHost
{
public:
    bool ready() override
    {
        return profileWorkerReady &&
               (ELXIE_PROFILE_CARD_MASK != 0u || profiles::kDevMockCardEnabled || profiles::kDevTouchCardsEnabled) &&
               blocks::cardScanReady() &&
               missionStore.linkReady();
    }
    const profiles::ProfileState *state() override { return missionStore.stateView(); }
    bool presentCard(uint8_t &card) override
    {
        // A valid physical profile card in the slot always wins. Otherwise (empty, unreadable or an
        // uncalibrated reader) the development virtual card counts, so the reader never blocks it.
        if (!cards::slotEmpty() && lastCardEvent >= 0 && lastCardEvent < profiles::kCardPatterns &&
            (ELXIE_PROFILE_CARD_MASK & (uint32_t{1} << static_cast<uint8_t>(lastCardEvent))) &&
            profileRegistration.acceptsCard(static_cast<uint8_t>(lastCardEvent)))
        {
            card = static_cast<uint8_t>(lastCardEvent);
            return true;
        }
        return profiles::kDevTouchCardsEnabled && touchCards.presentCard(card, millis()) &&
               profileRegistration.acceptsCard(card);
    }
    bool slotEmpty() override
    {
        const bool empty = cards::slotEmpty();
        if constexpr (profiles::kDevMockCardEnabled) {
            if (empty && !mockWarningShown_)
                Serial.printf("[DEV ONLY] Mock profile card %u active: physical card absent; links persist in profile storage. Disable ELXIE_DEV_MOCK_CARD_ID before real-card acceptance.\n",
                              static_cast<unsigned>(profiles::kDevMockCard));
            mockWarningShown_ = empty;
        }
        return empty;
    }
    bool queueCommit(const profile_storage::LinkIdentity &link, const char *name, uint8_t card) override
    {
        return missionStore.commitLink(link, name, card);
    }
    bool takeResult(profile_storage::LinkResult &result) override { return missionStore.takeLinkResult(result); }
    uint64_t randomId() override { return (static_cast<uint64_t>(esp_random()) << 32) | esp_random(); }
    uint32_t nowMs() override { return millis(); }
private:
    bool mockWarningShown_ = false;
};
static LinkHostAdapter linkHost;
static profiles::ProfileLinkService linkService(linkHost);

// Same profile.beginLink / profile.link service. In the development touch build, a begin that
// finds no card opens a short touch window; the robot still enforces its two-slot limit.
class LinkPortAdapter final : public product::LinkPort
{
public:
    bool ready() override { return linkService.ready(); }
    product::LinkStatus begin(std::string &linkId, std::string &cardId) override
    {
        const auto status = linkService.begin(linkId, cardId);
        if (!profiles::kDevTouchCardsEnabled || status != product::LinkStatus::CARD_NOT_PRESENT)
            return status;
        const profiles::ProfileState *state = missionStore.stateView();
        if (!state) return product::LinkStatus::BUSY;
        bool freeSlot = false;
        for (const auto &child : state->children) freeSlot = freeSlot || !child.id;
        if (!freeSlot) return product::LinkStatus::PROFILE_LIMIT;  // report capacity before any tap
        if (!touchCards.enrolling(millis()))
            Serial.println("[DEV ONLY] Touch enrollment open: tap ELXIE's head once to present a profile card.");
        touchCards.arm(millis());
        return status;
    }
    product::LinkStatus commit(const char *linkId, const char *profileId, const char *name,
                               std::string &outProfileId, std::string &outCardId) override
    {
        const auto status = linkService.commit(linkId, profileId, name, outProfileId, outCardId);
        if (status == product::LinkStatus::OK) touchCards.clear();  // the save is durable: card leaves
        return status;
    }
    void connectionClosed() override
    {
        linkService.connectionClosed();
        touchCards.clear();
    }
};
static LinkPortAdapter linkPort;

// Mission progress sync reads the committed profile store and records cloud confirmation in it.
class SyncSourceAdapter final : public profiles::SyncSource
{
public:
    bool robotId(uint32_t &id) override
    {
        uint32_t generation, profile;
        uint64_t revision;
        return profileWorkerReady && missionStore.companionSelection(id, generation, revision, profile);
    }
    profiles::SyncRead head(uint32_t robot, profiles::SyncCursor &out) override { return missionStore.syncHead(robot, out); }
    profiles::SyncRead changes(profiles::SyncCursor since, profiles::MissionChanges &out) override
    {
        return missionStore.syncChanges(since, out);
    }
    profiles::SyncRead snapshot(uint32_t robot, uint32_t generation, profiles::SyncSnapshot &out) override
    {
        return missionStore.syncSnapshot(robot, generation, out);
    }
    profiles::CloudResult confirmCloud(profiles::SyncCursor cursor) override
    {
        using Ack = profiles::MissionStore::CloudAck;
        switch (missionStore.confirmCloudSync(cursor))
        {
        case Ack::Confirmed: return profiles::CloudResult::Confirmed;
        case Ack::AlreadyConfirmed: return profiles::CloudResult::AlreadyConfirmed;
        case Ack::Pending: return profiles::CloudResult::Pending;
        case Ack::Busy: return profiles::CloudResult::Busy;
        case Ack::Rejected: return profiles::CloudResult::Rejected;
        default: return profiles::CloudResult::Failed;
        }
    }
    profiles::SyncRead cloudHead(uint32_t robot, profiles::SyncCursor &out) override
    {
        return missionStore.syncCloudHead(robot, out);
    }
};
static SyncSourceAdapter syncSource;
static profiles::CompanionSync companionSync(syncSource);

// Physical card insertion and the development idle tap share this selection path.
static bool selectProfileCard(uint8_t card)
{
    const auto id = missionStore.linkedProfileForCard(card);
    if (!id) return false;
    if (id == missionStore.active().profileId) return true;

    switchCard = card;
    profileSwitch = SwitchPhase::Settling;
    remoteNeedsNeutral = true;
    profile_storage::ProfileGreeting obsolete;
    missionStore.takeGreeting(obsolete);
    blocks::deactivate();
    robotController.beginProfileSwitch();
    controllerManager.revokeApp();
    localMenu.reset();
    return true;
}

static bool routeProfileCard(int8_t card)
{
    lastCardEvent = card;
    if (profileSwitch != SwitchPhase::Idle) return true;
    if (missionStore.consumeLinkCard(card)) return true;
    if (card < 0) return false;
    return selectProfileCard(static_cast<uint8_t>(card));
}

static bool prepareProfileDirectory(void *context)
{
    return static_cast<profile_storage::ProfileBankFiles*>(context)->prepareDirectory();
}

// Development setup only: a fresh lab robot with no profile banks gets one empty roster.
// MissionStore refuses unless both banks are absent, so existing links are never replaced.
// The robot ID scopes storage and caches; it is not an ownership credential.
static void provisionDevelopmentStore()
{
    if (!kDevBuild) return;
    const profiles::ProfileState *state = missionStore.stateView();
    char detail[48];
    if (state)
    {
        unsigned linked = 0;
        for (const auto &child : state->children) linked += child.id != 0;
        snprintf(detail, sizeof detail, "roster loaded, %u linked child%s", linked, linked == 1 ? "" : "ren");
    }
    else
        snprintf(detail, sizeof detail, "%s", missionStore.canProvision() ? "empty (no roster yet)"
                 : profileWorkerReady ? "roster loaded, saving at boot" : "no roster, cannot initialize");
    Serial.printf("[DEV ONLY] Profile store at boot: worker %s, %s\n", profileWorkerReady ? "ready" : "NOT ready", detail);
    if (!profileWorkerReady || !missionStore.canProvision()) return;
    const uint64_t mac = ESP.getEfuseMac();
    uint32_t robotId = static_cast<uint32_t>(mac ^ (mac >> 32));
    if (!robotId) robotId = 1;
    uint32_t generation = 0;
    while (!generation) generation = esp_random();  // a fresh roster never resumes old app cursors
    devProvisioning = missionStore.requestProvision(robotId, generation, prepareProfileDirectory, &missionBankFiles);
    Serial.printf("[DEV ONLY] Empty profile store: initializing robot %lu generation %lu %s\n",
                  static_cast<unsigned long>(robotId), static_cast<unsigned long>(generation),
                  devProvisioning ? "queued" : "refused");
}

// Removes only /ffat/profiles (children, links, stars, pet score, saved programs). Blocks programs and
// card calibration stay. Boot then initializes an empty roster. Needs the exact word ERASE.
static bool removeTree(const char *path, unsigned depth)
{
    DIR *dir = opendir(path);
    if (!dir) return false;
    bool ok = true;
    while (const dirent *entry = readdir(dir))
    {
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
        char child[160];
        if (snprintf(child, sizeof child, "%s/%s", path, entry->d_name) >= static_cast<int>(sizeof child)) { ok = false; continue; }
        struct stat info;
        if (stat(child, &info) != 0) { ok = false; continue; }
        if (S_ISDIR(info.st_mode)) ok = (depth < 4 && removeTree(child, depth + 1)) && ok;
        else ok = unlink(child) == 0 && ok;
    }
    closedir(dir);
    return rmdir(path) == 0 && ok;
}

bool devSerialCommand(const char *line);  // strong override of the weak default in RemotePairing.cpp
bool devSerialCommand(const char *line)
{
#if !defined(ELXIE_DEV_BUILD) || !ELXIE_DEV_BUILD
    return false;  // development builds only
#endif
    if (strncmp(line, "erase-profiles", 14) != 0) return false;
    if (strcmp(line, "erase-profiles ERASE") != 0)
    {
        Serial.println("[DEV ONLY] To erase every child profile on this robot, send exactly: erase-profiles ERASE");
        return true;
    }
    const bool ok = removeTree("/ffat/profiles", 0);
    Serial.printf("[DEV ONLY] Profile storage %s. Restarting.\n", ok ? "erased" : "erase incomplete");
    Serial.flush();
    delay(200);
    ESP.restart();
    return true;
}

static void serviceDevelopmentTouch(bool idleHome)
{
    if (devProvisioning)  // development builds: the empty roster set up at boot (not tied to touch cards)
    {
        profile_storage::LinkResult result;
        if (missionStore.takeLinkResult(result))
        {
            devProvisioning = false;
            Serial.println(result == profile_storage::LinkResult::Provisioned
                ? "[DEV ONLY] Empty profile roster initialized"
                : "[DEV ONLY] Profile roster initialization failed; check storage");
        }
    }
    if (!profiles::kDevTouchCardsEnabled) return;  // head-touch virtual cards: off unless enabled
    uint8_t card = 0;
    const auto now = millis();
    switch (touchCards.update(sensorManager.getSnapshot().touchActive, idleHome, missionStore.stateView(), now, card))
    {
    case profiles::TouchCardInput::Event::Presented:
        Serial.printf("[DEV ONLY] Touch presented virtual profile card %u\n", static_cast<unsigned>(card));
        buzzerController.playTone(1568, 80);
        break;
    case profiles::TouchCardInput::Event::NoFreeCard:
        Serial.println("[DEV ONLY] Touch ignored: no free profile card or slot");
        break;
    case profiles::TouchCardInput::Event::SwitchTap:
        if (profileSwitch == SwitchPhase::Idle && selectProfileCard(card))
            Serial.printf("[DEV ONLY] Touch selecting linked card %u\n", static_cast<unsigned>(card));
        break;
    default:
        break;
    }
}

static bool readCompanion(void *context, product::Companion &out)
{
    auto &store = *static_cast<profiles::MissionStore*>(context);
    if (!store.companionSelection(out.robotId, out.generation, out.selectionRevision, out.activeProfileId))
        return false;
    uint8_t score;
    if (out.activeProfileId && store.readPetScore({true, out.robotId, out.generation, out.activeProfileId}, score))
        out.petScore = score;
    return true;
}

static void servicePetScore(bool atHome, bool touching, bool startedPetting, uint32_t now)
{
    constexpr uint32_t idleDecayMs = 30000;
    static uint32_t profileId = 0;
    static uint32_t generation = 0;
    static uint32_t lastInteraction = 0;
    const auto owner = missionStore.active();
    if (owner.profileId != profileId || owner.generation != generation)
    {
        profileId = owner.profileId;
        generation = owner.generation;
        lastInteraction = now;
        startedPetting = false;
    }
    if (!atHome || touching) lastInteraction = now;
    const bool decay = atHome && !touching && now - lastInteraction >= idleDecayMs;
    if (decay) lastInteraction = now;
    uint8_t score;
    if (owner.valid && (startedPetting || decay) && missionStore.readPetScore(owner, score))
    {
        const uint8_t next = startedPetting ? (score < 100 ? score + 1 : score) : (score > 3 ? score - 3 : 0);
        if (next != score && missionStore.setPetScore(owner, next))
            productProtocol.notifyActivityChanged(product::Activity::IDLE);
    }
    missionStore.checkpointPet(now);
}

static void serviceProfileSwitch()
{
    if (profileSwitch == SwitchPhase::Idle) return;
    using Selection = profiles::MissionStore::Selection;
    Selection result = Selection::Pending;
    if (profileSwitch == SwitchPhase::Settling)
    {
        // Cancelling the host hides its feedback. A submitted result still runs to completion.
        missionHost.service();
        if (missionHost.savePending() || blocks::missionSavePending()) return;
        result = missionStore.selectLinkedCard(switchCard);
        if (result == Selection::Busy) return;
        if (result == Selection::Pending)
        {
            profileSwitch = SwitchPhase::Saving;
            return;
        }
    }
    else if (!missionStore.takeSelectionResult(result)) return;

    profileSwitch = SwitchPhase::Idle;
    robotController.finishProfileSwitch();
    // Only a durably committed change is reported; a repeat insertion never gets here.
    if (result == Selection::Selected) robotApi.profileSelectionCommitted();
    if (result != Selection::Selected && result != Selection::Unchanged)
        localMenu.profileSwitchFailed();
}
#endif

// Pairing and device info stay in the legacy format until P3.
static bool handleLegacyFrame(const char *frame, bool bleConnected, bool espNowConnected)
{
    JsonDocument filter;
    filter["type"] = true;
    filter["id"] = true;
    JsonDocument doc;
    if (deserializeJson(doc, frame, DeserializationOption::Filter(filter)))
        return false;
    const char *type = doc["type"] | "";
    const char *msgId = doc["id"] | "";
    if (strcmp(type, "pair_remote") == 0)
    {
        pairing::start();
        bleManager.sendTx(String("{\"v\":1,\"type\":\"pair_remote_ack\",\"id\":\"") + msgId +
                          "\",\"payload\":{\"started\":true,\"seconds\":30}}");
        return true;
    }
    if (strcmp(type, "cancel_pair_remote") == 0)
    {
        pairing::cancel();
        return true;
    }
    if (strcmp(type, "unpair_remote") == 0)
    {
        pairing::forget();
        return true;
    }
    if (strcmp(type, "device_info_request") == 0)
    {
        String macAddress = BLEDevice::getAddress().toString().c_str();
        macAddress.toUpperCase();
        macAddress.replace(":", "");
        bleManager.sendTx(BleProtocol::serializeDeviceInfo(
            msgId, macAddress.c_str(), DEVICE_NAME, FIRMWARE_VERSION, bleConnected, espNowConnected,
            sensorManager.isOledPresent(), sensorManager.isMpu6050Present(), pairing::remoteMacString().c_str(),
            espNowManager.hasStoredRemote()));
        return true;
    }
    return false;
}

void setup()
{
    Serial.begin(115200);
    pairing::markBootStart(); // touch held at power-on = pair a remote (checked at the end of setup)
    delay(1000);

    Serial.println();
    Serial.println("Starting ELXIE Firmware (Local OLED Menu & Control Arbitration)...");
    // One line that says which firmware this is and how it drives (compare with the remote's).
    Serial.printf("ROBOT fw %s (v%s, built %s %s) leftMotorInvert=%d rightMotorInvert=%d freeRideSpeed=%d%%\n",
                  ROBOT_FW_DATE, FIRMWARE_VERSION, __DATE__, __TIME__, MOTOR_B_INVERT, MOTOR_A_INVERT,
                  (int)(RC_SPEED_SCALE * 100 + 0.5f));

    // Initialize HAL Modules
    motorController.begin();
    sensorManager.begin();
    ledController.begin();
    displayController.begin(sensorManager.isOledPresent());
    buzzerController.begin();
    batteryManager.begin();

    // Initialize Core Logic Modules
    gameManager.begin(&displayController, &ledController, &buzzerController, &bleManager, &motorController);
    localMenu.begin(&displayController, &robotController);
    petMode.begin(&ledController, &buzzerController);
    robotController.begin(&motorController, &ledController, &displayController, &buzzerController, &localMenu, &gameManager);
    controllerManager.begin(&robotController);
    robotApi.begin(robotController, controllerManager, sensorManager, ledController, buzzerController, productProtocol);
    productProtocol.begin(&robotApi, &bleSink);
#ifndef ELXIE_SIM_PROFILES
    robotApi.setCompanionSource(readCompanion, &missionStore);
    robotApi.setLinkPort(&linkPort);
    robotApi.setSyncPort(&companionSync);
#endif

    // Elxie Blocks engine (needs the HAL above; adds its BLE service in bleManager.begin)
    blocks::begin(ledController, displayController, robotController);
    // Blocks mounts FFat before the mission store tries to open its banks.
#ifdef ELXIE_SIM_PROFILES
    Serial.println("[MISSIONS] Simulated child, RAM-only progress");
#ifdef ELXIE_SIM_UNLOCK_ALL
    Serial.println("[TEST ONLY] All missions unlocked");
#endif
    missionHost.begin(&displayController, &ledController, &buzzerController, &simProfiles, &simProfiles);
    blocks::setMissionPorts(&simProfiles, &simProfiles); // Adventure 2 (Card Magic) runs in Blocks mode
#else
    // Bank load/initialize/commit keep several ProfileState copies and two record buffers on this
    // stack, below FATFS's own frames. 6144 bytes overflowed on first-boot initialization.
    constexpr uint32_t storageStackBytes = 16384;
    const bool existingProfiles = missionStore.begin();
    if (const auto* saved = existingProfiles ? missionStore.committedState() : nullptr)
        for (const auto& child : saved->children)
            if (child.id && child.reviewMissions)
                Serial.printf("[PROFILE] %lu: old stars to review, missions 0x%06lx\n",
                              (unsigned long)child.id, (unsigned long)child.reviewMissions);
    profileWorkerReady = (existingProfiles || missionStore.canProvision()) &&
        xTaskCreate(serviceMissionStorage, "missionStorage", storageStackBytes, &missionStore,
                    tskIDLE_PRIORITY + 1, nullptr) == pdPASS;
    if (!profileWorkerReady)
        Serial.println("[MISSIONS] Profile storage unavailable. Check setup or recovery.");
    auto* store = profileWorkerReady ? &missionStore : nullptr;
    if (profileWorkerReady)
        blocks::setProfileCardHandler(routeProfileCard);
    provisionDevelopmentStore();
    app::configureProfilePrograms(missionStore.protectsPrograms(), store);
    missionHost.begin(&displayController, &ledController, &buzzerController, store, store);
    blocks::setMissionPorts(store, store); // Adventure 2 (Card Magic) runs in Blocks mode
#endif
    robotController.setMissionHost(&missionHost);

    // Gyro straight-line hold for Free Ride and app driving (MPU set up by now)
    motorController.beginGyro(sensorManager.isMpu6050Present());

    // Initialize Communication Modules
    bleManager.begin(DEVICE_NAME);
    espNowManager.begin(REMOTE_MAC);

    // Remote pairing (Stage 5)
    pairing::begin(displayController, ledController, buzzerController, robotController, bleManager);
    if (pairing::bootTouchHeld())
        pairing::start();
}

void loop()
{
    // 1. Update HAL services (in Blocks mode the block engine reads the sensors itself)
    const bool blocksMode = blocks::active();
    if (!blocksMode)
        sensorManager.update();
    batteryManager.service(buzzerController);

    // 2. Update Communication services
    bleManager.update();
    espNowManager.update();
    pairing::pollSerial();
    pairing::update();
    const bool pairingMode = pairing::active();

    // 3. Controller ownership: the remote by default; the app only after it explicitly takes control
    bool bleConnected = bleManager.isConnected();
    bool espNowConnected = espNowManager.isConnected();
    controllerManager.update(bleConnected, espNowConnected);
    static bool wasBleConnected = false;
    static uint32_t lastBleConnection = 0;
    if (bleConnected != wasBleConnected || bleManager.connectionCount() != lastBleConnection)
    { // a new or ended app connection starts from a clean protocol state (new hello needed)
        wasBleConnected = bleConnected;
        lastBleConnection = bleManager.connectionCount();
        productProtocol.onDisconnect();
        robotApi.onAppDisconnected();
    }

    // Handle physical profile input before accepting app or remote controls.
    bool awaitingBootCard = false;
#ifndef ELXIE_SIM_PROFILES
    awaitingBootCard = profileWorkerReady && missionStore.protectsPrograms() && !blocks::cardScanReady();
#endif
    const bool wasSwitching = robotController.profileSwitching();
    blocks::pollCards();
#ifndef ELXIE_SIM_PROFILES
    if (profileWorkerReady)
    {
        serviceProfileSwitch();
        linkService.service();
        companionSync.service();
    }
#endif
    const bool discardInput = awaitingBootCard || wasSwitching || robotController.profileSwitching();
    if (discardInput) bleManager.discardReceivedFrames();

    // 4. Petting at home (hold the touch pad), then the home screen: idle eyes (blushing
    //    while petted), or the icon menu once the remote is used; Free Ride screen
    const bool atHome = !blocksMode && !pairingMode && !robotController.profileSwitching() &&
                        robotController.getState().mode == TopLevelState::IDLE;
#ifndef ELXIE_SIM_PROFILES
    if (profileWorkerReady)
    {
        // Enrollment and switching never move the motors, so low battery does not block them.
        serviceDevelopmentTouch(atHome && profileSwitch == SwitchPhase::Idle);
        if (pairingMode) missionStore.cancelLinkCapture();
        // Collect before routing app commands so protected slots are never exposed.
        missionStore.active();
        if (missionStore.protectsPrograms() != app::profileProgramsProtected())
            app::configureProfilePrograms(missionStore.protectsPrograms(), &missionStore);
        {   // saved programs belong to the active child; the app link is granted after its handshake
            const auto owner = missionStore.active();
            const uint8_t scopeState = robotController.profileSwitching() ? 2 : (owner.valid ? 1 : 0);
            app::setAppSession(bleConnected && productProtocol.handshakeDone(), scopeState, owner.profileId, owner.generation);
        }
        profile_storage::ProfileGreeting greeting;
        if (atHome && missionStore.takeGreeting(greeting)) // also on low battery: it never moves the motors
            localMenu.greetProfile(greeting.displayName);
    }
#endif
    bool touchForPet = sensorManager.getSnapshot().touchActive;
#ifndef ELXIE_SIM_PROFILES
    if (profiles::kDevTouchCardsEnabled && touchCards.enrolling(millis())) touchForPet = false;  // enrollment owns touch
    const bool wasPetting = petMode.petting();
#endif
    petMode.update(atHome, atHome && touchForPet);
#ifndef ELXIE_SIM_PROFILES
    if (profileWorkerReady && !robotController.profileSwitching())
        servicePetScore(atHome, touchForPet, atHome && !wasPetting && petMode.petting(), millis());
#endif
    if (!blocksMode)
    {
        localMenu.update(batteryManager.isLow(), espNowConnected, pairingMode, petMode.blushing());
    }

    // 5. Process incoming BLE frames (at most the 6 the receive queue can hold)
    char frame[RxFrameAssembler::MAX_FRAME + 1];
    size_t frameLen = 0;
    for (uint8_t n = 0; !discardInput && n < 6 && bleManager.popFrame(frame, sizeof frame, frameLen); n++)
    {
        if (!handleLegacyFrame(frame, bleConnected, espNowConnected))
            productProtocol.onFrame(frame, millis());
    }

    // 6. Process incoming ESP-NOW messages
    LegacyRemoteCommandPacket packet;
    if (espNowManager.getLatestLegacyCommand(packet))
    {
        const auto event = EspNowProtocol::normalizeLegacyInput(packet);
        if (!discardInput && remoteNeedsNeutral)
        {
            // Discard this packet too. Navigation and drive need a later fresh packet.
            if (event.type == InputEventType::JOYSTICK && !packet.sw && !packet.btn1 && !packet.btn2 &&
                !event.data.joystick.x && !event.data.joystick.y)
                remoteNeedsNeutral = false;
        }
        else if (!discardInput)
        {
            if (controllerManager.getActiveOwner() == InputSource::ESP_NOW && !blocksMode && !pairingMode)
                localMenu.handleInput(event);
            controllerManager.processInputEvent(event);
        }
    }

    // 7. Update Robot Controller state machine
    if (!pairingMode) // the pairing screen owns the OLED meanwhile
        robotController.update(sensorManager.getSnapshot(), batteryManager.isLow());

    // 7a. Motors: gyro straight-line hold and trim (Blocks mode drives the motors itself)
    if (!blocksMode)
        motorController.update();

    // 7b. Elxie Blocks: Blocks BLE service, and the block engine while in Blocks mode
    blocks::loop();

    // 8. Tell the app what changed on the robot, then telemetry (status always, sensors while the app owns control)
    robotApi.loop(pairingMode);
    productProtocol.tick(millis());
}

#endif  // ELXIE_SYNC_FIXTURE
