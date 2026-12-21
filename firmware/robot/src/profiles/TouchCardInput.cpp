#include "TouchCardInput.h"

namespace profiles {
namespace {

bool cardLinked(const ProfileState& state, uint8_t card) {
    for (const auto& child : state.children)
        if (child.id && child.card == card) return true;
    return false;
}

// Lowest unallocated stable code, only while a robot slot is free.
bool freeCard(const ProfileState& state, uint8_t& card) {
    bool slot = false;
    for (const auto& child : state.children) slot = slot || !child.id;
    if (!slot) return false;
    for (uint8_t code = 0; code < kCardPatterns; ++code)
        if ((kTouchCardMask & (uint32_t{1} << code)) && !cardLinked(state, code)) {
            card = code;
            return true;
        }
    return false;
}

// Two linked children: the one that is not active. Otherwise there is nothing to switch to.
bool otherCard(const ProfileState& state, uint8_t& card) {
    const Child* other = nullptr;
    unsigned linked = 0;
    for (const auto& child : state.children) {
        if (!child.id) continue;
        ++linked;
        if (child.id != state.activeId) other = &child;
    }
    if (linked < 2 || !other) return false;
    card = other->card;
    return true;
}

}  // namespace

void TouchCardInput::expire(uint32_t now) {
    if (armed_ && now - armedAt_ >= kWindowMs) armed_ = false;
    if (present_ && now - presentedAt_ >= kPresenceMs) present_ = false;
}

void TouchCardInput::arm(uint32_t now) {
    expire(now);
    if (present_) return;
    armed_ = true;
    armedAt_ = now;
}

void TouchCardInput::clear() {
    armed_ = false;
    present_ = false;
}

bool TouchCardInput::enrolling(uint32_t now) {
    expire(now);
    return armed_ || present_;
}

bool TouchCardInput::presentCard(uint8_t& card, uint32_t now) {
    expire(now);
    if (!present_) return false;
    card = card_;
    return true;
}

TouchCardInput::Event TouchCardInput::update(bool touch, bool idleHome, const ProfileState* state,
                                             uint32_t now, uint8_t& card) {
    expire(now);
    if (!started_) {
        // A touch already held at boot or when enabled is not a deliberate press.
        started_ = true;
        sample_ = stable_ = touch;
        changedAt_ = now;
        return Event::None;
    }
    if (touch != sample_) {
        sample_ = touch;
        changedAt_ = now;
    }
    if (sample_ == stable_ || now - changedAt_ < kDebounceMs) return Event::None;
    stable_ = sample_;

    if (stable_) {  // debounced press: counted once, however long it is held
        pressedAt_ = now;
        const bool enrollment = armed_ || present_;
        tapCandidate_ = idleHome && !enrollment;
        if (!armed_ || present_ || !idleHome) return Event::None;
        if (!state || !freeCard(*state, card)) return Event::NoFreeCard;
        armed_ = false;
        present_ = true;
        card_ = card;
        presentedAt_ = now;
        return Event::Presented;
    }

    // Debounced release: a short tap that began and ended at idle home, outside enrollment.
    const bool tap = tapCandidate_ && idleHome && !armed_ && !present_ && now - pressedAt_ <= kTapMaxMs;
    tapCandidate_ = false;
    if (!tap || !state || !otherCard(*state, card)) return Event::None;
    return Event::SwitchTap;
}

}  // namespace profiles
