#pragma once

#include <stdint.h>

#include "ProfileState.h"

namespace profiles {

// Development-only virtual profile cards from the head touch sensor, for the normal
// esp32s3_dev build until the physical reader is calibrated. platformio.ini sets
// -DELXIE_DEV_BUILD=1 -DELXIE_DEV_TOUCH_CARDS=1 for that environment only; a release
// environment must leave both unset. The fixture and simulated-profile builds never use it.
#ifndef ELXIE_DEV_TOUCH_CARDS
#define ELXIE_DEV_TOUCH_CARDS 0
#endif
#if ELXIE_DEV_TOUCH_CARDS && !defined(ELXIE_SYNC_FIXTURE) && !defined(ELXIE_SIM_PROFILES)
#if !defined(ELXIE_DEV_BUILD) || !ELXIE_DEV_BUILD
#error "ELXIE_DEV_TOUCH_CARDS requires explicit ELXIE_DEV_BUILD=1; disable it for release"
#endif
inline constexpr bool kDevTouchCardsEnabled = true;
#else
inline constexpr bool kDevTouchCardsEnabled = false;
#endif

// Stable profile card codes from docs/firmware/CODE_CARDS.md: Owl 12, Turtle 13.
inline constexpr uint8_t kOwlCard = 12;
inline constexpr uint8_t kTurtleCard = 13;
inline constexpr uint32_t kTouchCardMask = (uint32_t{1} << kOwlCard) | (uint32_t{1} << kTurtleCard);

// Replaceable reader input. A tap during a short enrollment window presents one unallocated
// virtual card, which stays present through naming and the save, like a card left in the slot.
// It never creates or saves a child itself: profile.beginLink and profile.link do that.
// Outside enrollment, a short deliberate tap at the idle home screen asks to switch to the
// other linked child through the normal card-selection path. Holds are left to petting.
class TouchCardInput {
public:
    static constexpr uint32_t kWindowMs = 30u * 1000u;     // refreshed by each beginLink without a card
    static constexpr uint32_t kPresenceMs = 3u * 60u * 1000u;  // covers naming and backend reservation
    static constexpr uint32_t kDebounceMs = 50;
    static constexpr uint32_t kTapMaxMs = 450;              // below PetMode's 500 ms petting hold

    enum class Event : uint8_t { None, Presented, NoFreeCard, SwitchTap };

    // A profile.beginLink found no card: wait for a tap. No effect while a card is present.
    void arm(uint32_t now);
    // Cancellation, disconnect or a committed link: the virtual card leaves the slot.
    void clear();
    // Enrollment owns the touch sensor: suppress petting while this is true.
    bool enrolling(uint32_t now);
    bool presentCard(uint8_t& card, uint32_t now);

    // Every loop pass. idleHome: home screen, no activity, no switch or pairing in progress.
    // state: committed profile state, or null while storage is busy (taps are then ignored).
    // Presented: card = the virtual card now present. SwitchTap: card = the other linked child's card.
    Event update(bool touch, bool idleHome, const ProfileState* state, uint32_t now, uint8_t& card);

private:
    void expire(uint32_t now);

    bool armed_ = false;
    uint32_t armedAt_ = 0;
    bool present_ = false;
    uint8_t card_ = 0;
    uint32_t presentedAt_ = 0;

    bool sample_ = false;
    bool stable_ = false;
    bool started_ = false;
    uint32_t changedAt_ = 0;
    uint32_t pressedAt_ = 0;
    bool tapCandidate_ = false;  // the press began at idle home, outside enrollment
};

}  // namespace profiles
