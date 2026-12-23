#include "Mission3xRules.h"

#include "Adventure3Config.h"

namespace mission
{
static uint8_t countBits(uint8_t v)
{
    uint8_t n = 0;
    for (; v; v &= (uint8_t)(v - 1))
        n++;
    return n;
}

void Mission3xRules::begin(Ms now, uint32_t)
{
    rule_ = RuleAction::NONE;
    stars_ = triggers_ = tried_ = 0;
    asking_ = guarding_ = nudged_ = ruleSent_ = false;
    lastProgress_ = now;
}

void Mission3xRules::finish(MissionStep &out) const
{
    out.done = true;
    out.stars = stars_;
    out.evidence = (uint8_t)(EVIDENCE_BASE | (stars_ >= 3 ? EVIDENCE_BONUS : 0));
}

void Mission3xRules::raise(MissionStep &out, uint8_t stars)
{
    if (stars <= stars_)
        return;
    stars_ = stars;
    out.add(FeedbackKind::SENSE_STARS, stars_);
    if (stars_ >= 3)
        finish(out);
}

void Mission3xRules::fired(MissionStep &out)
{
    switch (id_)
    {
    case MissionId::M3_3:
        if (triggers_ < 255)
            triggers_++;
        out.add(FeedbackKind::RULE_TRIGGERED, triggers_);
        if (!stars_)
        {
            raise(out, 1);
        }
        else if (triggers_ >= 2)
        {
            out.add(FeedbackKind::SENSE_ASK);
            asking_ = true;
        }
        break;
    case MissionId::M3_4:
        if (rule_ != RuleAction::STOP)
            tried_ |= (uint8_t)(1u << (uint8_t)rule_);
        out.add(FeedbackKind::RULE_TRIGGERED, countBits(tried_));
        if (tried_)
            raise(out, countBits(tried_) >= 3 ? 3 : 1);
        break;
    default: // M3_5: counts only while guarding
        if (!guarding_)
            return;
        if (triggers_ < 255)
            triggers_++;
        out.add(FeedbackKind::RULE_TRIGGERED, triggers_);
        if (triggers_ >= cfg::GUARD_WIN)
            raise(out, 1);
        break;
    }
}

MissionStep Mission3xRules::step(Ms now, const Observation &obs)
{
    MissionStep out;
    const bool guardRun = id_ == MissionId::M3_5;
    if (guardRun)
    {
        const bool on = obs.selfDriving && rule_ != RuleAction::NONE;
        if (on && !guarding_)
        {
            guarding_ = true;
            guardSince_ = now;
            triggers_ = 0;
        }
        else if (!on)
        {
            guarding_ = false;
        }
    }

    const SenseEvent &e = obs.sense;
    switch (e.kind)
    {
    case SenseEvent::Kind::RULE_SET:
    {
        const uint8_t a = (uint8_t)e.action;
        if (a == 0 || a > RULE_ACTION_MAX || (id_ == MissionId::M3_3 && e.action != RuleAction::STOP))
        {
            out.add(FeedbackKind::RULE_REFUSED, a);
            break;
        }
        rule_ = e.action;
        ruleSent_ = true;
        lastProgress_ = now;
        asking_ = false;
        if (guardRun)
            guarding_ = false; // a new rule starts a new guard
        out.add(FeedbackKind::RULE_OK, a);
        break;
    }
    case SenseEvent::Kind::RULE_FIRED:
        if (rule_ != RuleAction::NONE && e.action == rule_)
        {
            lastProgress_ = now;
            if (e.performed)
                fired(out);
            else
                out.add(FeedbackKind::RULE_BLOCKED, (uint8_t)e.action); // only a finished action counts
        }
        break;
    case SenseEvent::Kind::ANSWER:
        if (asking_)
        {
            asking_ = false;
            if (e.yes)
                raise(out, 3);
        }
        break;
    case SenseEvent::Kind::LEAVE:
        if (stars_)
            finish(out);
        return out;
    case SenseEvent::Kind::NONE:
        break;
    }
    if (out.done)
        return out;

    if (guardRun && guarding_ && triggers_ >= cfg::GUARD_WIN && since(now, guardSince_) >= cfg::GUARD_BONUS_MS)
    {
        raise(out, 3);
        return out;
    }
    if (!ruleSent_ && !nudged_ && since(now, lastProgress_) >= cfg::HINT_NUDGE_MS)
    {
        nudged_ = true;
        out.add(FeedbackKind::HINT_NUDGE, 0);
    }
    return out;
}
} // namespace mission
