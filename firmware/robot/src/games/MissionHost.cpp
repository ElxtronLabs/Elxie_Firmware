#include "MissionHost.h"

#include "../blocks/face.h"
#include "missions/Progression.h"

using namespace mission;

namespace
{
const char *actionName(uint8_t a)
{
    switch (a)
    {
    case Mission11ZoomZoom::FORWARD: return "Forward";
    case Mission11ZoomZoom::BACKWARD: return "Back";
    case Mission11ZoomZoom::LEFT: return "Left";
    case Mission11ZoomZoom::RIGHT: return "Right";
    case Mission11ZoomZoom::STOP: return "Stop";
    default: return "Spin";
    }
}
constexpr uint32_t REACTION_MS = 900;
constexpr uint32_t END_SCREEN_MS = 3500;
} // namespace

void MissionHost::begin(DisplayController *display, LedController *leds, BuzzerController *buzzer, ProfilePort *profile,
                        ProgressPort *progress)
{
    display_ = display;
    leds_ = leds;
    buzzer_ = buzzer;
    profile_ = profile;
    progress_ = progress;
    runner_.begin(profile, progress);
    active_ = false;
}

void MissionHost::light(uint8_t r, uint8_t g, uint8_t b)
{
    if (leds_)
        leds_->setStripColor(r, g, b);
    ledOffAt_ = 0;
}

void MissionHost::say(const char *big, const char *small, uint32_t ms)
{
    face.message(big, small);
    screenUntil_ = millis() + ms;
}

bool MissionHost::progress(uint8_t (&best)[MISSION_COUNT]) const
{
    if (!profile_ || !progress_)
        return false;
    const ProfileInfo who = profile_->active();
    ProgressView view;
    if (!who.valid || !progress_->read(who.profileId, who.generation, view))
        return false;
    for (uint8_t i = 0; i < MISSION_COUNT; i++)
        best[i] = view.bestStars[i];
    return true;
}

bool MissionHost::start(MissionId id)
{
    if (!available() || active_)
        return false;
    if (progression::adventureOf(id) != 1)
        return false; // Adventures 2 and 3 run in Blocks mode (Card Magic, Bat Ears), not in GAME mode
    const MissionRunner::BeginResult r = runner_.startAttempt(id, millis());
    if (r != MissionRunner::BeginResult::OK)
    {
        Serial.printf("[MISSION] %d not started (%d)\n", (int)id, (int)r);
        if (buzzer_)
            buzzer_->playTone(300, 200); // "not yet"
        return false;
    }
    Serial.printf("[MISSION] %d started, attempt %lu\n", (int)id, (unsigned long)runner_.key().attemptId);
    active_ = true;
    id_ = id;
    done_ = false;
    seen_ = 0;
    last_ = StepResult();
    endScreenUntil_ = 0;
    face.setActive(true);
    return true;
}

void MissionHost::cancel()
{
    if (!active_)
        return;
    const Phase previous = runner_.phase();
    const StepResult result = runner_.cancel(millis());
    if (previous != result.phase && result.phase == Phase::CANCELLED)
        Serial.println("[MISSION] cancelled");
    if (leds_)
        leds_->setStripColor(0, 0, 0);
    ledOffAt_ = 0;
    active_ = false;
    done_ = false;
}

void MissionHost::service()
{
    if (!active_ && runner_.phase() == Phase::EVALUATING)
        runner_.step(millis(), Observation()); // resolves silently for the child who earned it
}

void MissionHost::present(const StepResult &r)
{
    for (uint8_t i = 0; i < r.feedbackCount; i++)
    {
        const Feedback &f = r.feedback[i];
        char small[24];
        switch (f.kind)
        {
        case FeedbackKind::INVITE:
            if (id_ == MissionId::M1_4)
                say("Delivery!", "Cup on my back", 1000);
            else if (id_ == MissionId::M1_3)
                say("Park it!", "Slow and gentle", 1000);
            else if (id_ == MissionId::M1_2)
                say("Go & Stop!", "Watch me", 1000);
            else
                say("Zoom Zoom!", "Drive me", 1000);
            if (buzzer_)
                buzzer_->playTone(900, 120);
            break;
        case FeedbackKind::ACTION_SEEN:
            seen_++;
            snprintf(small, sizeof small, "%u of 5", (unsigned)seen_);
            say(actionName(f.arg), small, REACTION_MS); // the text stays; a face change would replace it
            if (buzzer_)
                buzzer_->playTone(1200 + 100 * f.arg, 80);
            if (leds_)
            {
                leds_->setStripColor(0, 160, 0);
                ledOffAt_ = millis() + 300;
            }
            break;
        case FeedbackKind::HINT_NUDGE:
            if (id_ == MissionId::M1_4)
                say("Drive", "then stop softly", 2500);
            else if (id_ == MissionId::M1_3)
                say(f.arg == 1 ? "Back up" : "Park", f.arg == 1 ? "a little" : "in the garage", 2500);
            else if (id_ == MissionId::M1_2)
                say(f.arg == 0 ? "Green" : "Red", f.arg == 0 ? "means drive" : "means stop", 2500);
            else
                say("Try", actionName(f.arg), 2500);
            break;
        case FeedbackKind::SIGNAL_GO:
            say("GO!", "Drive!", 60000);
            light(0, 200, 0);
            if (buzzer_)
                buzzer_->playTone(1400, 120);
            break;
        case FeedbackKind::SIGNAL_STOP:
            say("STOP!", "Let go", 60000);
            light(220, 0, 0);
            if (buzzer_)
                buzzer_->playTone(500, 200);
            break;
        case FeedbackKind::ROUND_CLEAN:
            snprintf(small, sizeof small, "%u of 5", (unsigned)f.arg);
            say("Nice!", small, 1500);
            light(0, 0, 0);
            if (buzzer_)
                buzzer_->playTone(1800, 150);
            break;
        case FeedbackKind::ROUND_MISS_GO:
            say("Oops", "Go on green", 1800);
            light(0, 0, 0);
            if (buzzer_)
                buzzer_->playTone(350, 250);
            break;
        case FeedbackKind::ROUND_MISS_STOP:
            say("Oops", "Stop on red", 1800);
            light(0, 0, 0);
            if (buzzer_)
                buzzer_->playTone(350, 250);
            break;
        case FeedbackKind::PARK_OK:
            say("Parked!", f.arg == 1 ? "Once more?" : "Twice!", 2500);
            light(0, 0, 0);
            if (buzzer_)
                buzzer_->playTone(1800, 150);
            break;
        case FeedbackKind::PARK_BUMP:
            say("Bump!", "Back out, go slow", 2500);
            if (buzzer_)
                buzzer_->playTone(350, 250);
            break;
        case FeedbackKind::DELIVERY_SHORT:
            say("Not there yet", "Go a bit further", 2500);
            if (buzzer_)
                buzzer_->playTone(350, 250);
            break;
        case FeedbackKind::DELIVERY_LONG:
            say("Too far", "Try a shorter drive", 2500);
            if (buzzer_)
                buzzer_->playTone(350, 250);
            break;
        case FeedbackKind::DELIVERY_OK:
            say("Delivered!", f.arg ? "Soft stop!" : "Stop softer next time", 2500);
            if (buzzer_)
                buzzer_->playTone(1800, 150);
            break;
        case FeedbackKind::HINT_EXAMPLE:
            if (id_ == MissionId::M1_4)
                say("Like this", "Roll, then ease off", 3500);
            else if (id_ == MissionId::M1_3)
                say("Like this", "Roll in slowly", 3500);
            else
                say("Like this", actionName(f.arg), 3500);
            break;
        case FeedbackKind::CELEBRATE:
            snprintf(small, sizeof small, "%u star%s", (unsigned)f.arg, f.arg == 1 ? "" : "s");
            say("Well done!", small, END_SCREEN_MS);
            if (buzzer_)
                buzzer_->playTone(1600, 300);
            if (leds_)
            {
                leds_->setStripColor(0, 200, 0);
                ledOffAt_ = millis() + END_SCREEN_MS;
            }
            break;
        case FeedbackKind::SAVE_PROBLEM:
            say("Oops", "Can't save", 3000);
            break;
        default: // Adventure 2 card feedback: shown by Card Magic (src/blocks/card_magic), not here
            break;
        }
    }
}

StepResult MissionHost::update(const Observation &obs)
{
    if (!active_)
        return StepResult();
    const uint32_t now = millis();
    StepResult r = runner_.step(now, obs);
    last_ = r;
    present(r);
    if (ledOffAt_ && (int32_t)(now - ledOffAt_) >= 0)
    {
        ledOffAt_ = 0;
        if (leds_)
            leds_->setStripColor(0, 0, 0);
    }
    // between reactions the screen asks the child to drive
    if (id_ == MissionId::M1_1 && r.phase == Phase::RUNNING && (int32_t)(now - screenUntil_) >= 0)
    {
        char small[24];
        snprintf(small, sizeof small, "%u of 5", (unsigned)seen_);
        face.message("Drive!", small);
        screenUntil_ = now + 60000;
    }
    if (id_ == MissionId::M1_4 && r.phase == Phase::RUNNING && (int32_t)(now - screenUntil_) >= 0)
    {
        face.message("Deliver!", "Drive, then stop");
        screenUntil_ = now + 60000;
    }
    if (id_ == MissionId::M1_3 && r.phase == Phase::RUNNING && (int32_t)(now - screenUntil_) >= 0)
    {
        face.message("Park!", "Go in slowly");
        screenUntil_ = now + 60000;
    }
    if (!done_ && (r.phase == Phase::COMPLETED || r.phase == Phase::CANCELLED || r.phase == Phase::FAILED))
    {
        if (r.phase == Phase::COMPLETED)
            Serial.printf("[MISSION] %u completed with %u stars\n", (unsigned)id_, (unsigned)r.stars);
        else if (r.phase == Phase::CANCELLED)
            Serial.printf("[MISSION] %u cancelled after profile changed\n", (unsigned)id_);
        else
            Serial.printf("[MISSION] %u result could not be saved\n", (unsigned)id_);
        done_ = true;
        if (!endScreenUntil_)
            endScreenUntil_ = now + (r.phase == Phase::COMPLETED ? END_SCREEN_MS : 1500);
        if (r.phase == Phase::CANCELLED)
            endScreenUntil_ = now;
    }
    return r;
}
