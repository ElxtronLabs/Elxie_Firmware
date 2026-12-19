#include "MissionHost.h"

#include "../blocks/face.h"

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

void MissionHost::say(const char *big, const char *small, uint32_t ms)
{
    face.message(big, small);
    screenUntil_ = millis() + ms;
}

bool MissionHost::start(MissionId id)
{
    if (!available() || active_)
        return false;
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
    runner_.cancel(millis());
    Serial.println("[MISSION] cancelled");
    if (leds_)
        leds_->setStripColor(0, 0, 0);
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
            say("Zoom Zoom!", "Drive me", 1000);
            if (buzzer_)
                buzzer_->playTone(900, 120);
            break;
        case FeedbackKind::ACTION_SEEN:
            seen_++;
            snprintf(small, sizeof small, "%u of 5", (unsigned)seen_);
            say(actionName(f.arg), small, REACTION_MS);
            face.show(1); // happy
            if (buzzer_)
                buzzer_->playTone(1200 + 100 * f.arg, 80);
            if (leds_)
            {
                leds_->setStripColor(0, 160, 0);
                ledOffAt_ = millis() + 300;
            }
            break;
        case FeedbackKind::HINT_NUDGE:
            say("Try", actionName(f.arg), 2500);
            break;
        case FeedbackKind::HINT_EXAMPLE:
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
    if (r.phase == Phase::RUNNING && (int32_t)(now - screenUntil_) >= 0)
    {
        char small[24];
        snprintf(small, sizeof small, "%u of 5", (unsigned)seen_);
        face.message("Drive!", small);
        screenUntil_ = now + 60000;
    }
    if (!done_ && (r.phase == Phase::COMPLETED || r.phase == Phase::CANCELLED || r.phase == Phase::FAILED))
    {
        done_ = true;
        if (!endScreenUntil_)
            endScreenUntil_ = now + (r.phase == Phase::COMPLETED ? END_SCREEN_MS : 1500);
        if (r.phase == Phase::CANCELLED)
            endScreenUntil_ = now;
    }
    return r;
}
