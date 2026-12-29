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

static constexpr uint8_t bit(RuleAction a) { return (uint8_t)(1u << (uint8_t)a); }

// 3.4: the actions that fit each scene (Star Guide, Silly Rules), by Scene.
static constexpr uint8_t kFits[SCENE_COUNT] = {
    bit(RuleAction::BACK) | bit(RuleAction::SPIN),  // a monster
    bit(RuleAction::STOP) | bit(RuleAction::BACK),  // rock ahead
    bit(RuleAction::HAPPY) | bit(RuleAction::BEEP), // a friend
    bit(RuleAction::STOP) | bit(RuleAction::BEEP),  // a sleepy cat on the road
    bit(RuleAction::GO),                            // a clear road
};

void Mission3xRules::begin(Ms now, uint32_t seed, uint16_t)
{
    rule_ = firstIdea_ = RuleAction::NONE;
    met_ = evidence_ = triggers_ = stopRuns_ = plans_ = 0;
    asking_ = guarding_ = nudged_ = ruleSent_ = runWorked_ = false;
    scenePos_ = solved_ = streak_ = 0;
    sceneShown_ = missed_ = again_ = false;
    for (uint8_t i = 0; i < SCENE_COUNT; i++)
        order_[i] = (Scene)i;
    for (uint8_t i = SCENE_COUNT - 1; i > 0; i--)
    {
        seed = seed * 1664525u + 1013904223u;
        const uint8_t j = (uint8_t)((seed >> 16) % (i + 1u));
        const Scene t = order_[i];
        order_[i] = order_[j];
        order_[j] = t;
    }
    lastProgress_ = now;
}

void Mission3xRules::finish(MissionStep &out) const
{
    out.done = true;
    out.evidence = evidence_;
}

bool Mission3xRules::allowed(RuleAction a) const
{
    if (a == RuleAction::NONE || (uint8_t)a > RULE_ACTION_MAX)
        return false;
    switch (id_)
    {
    case MissionId::M3_3: return a != RuleAction::GO;
    case MissionId::M3_4: return !asking_ && !(again_ && a == firstIdea_);
    default: return a == RuleAction::STOP || a == RuleAction::BEEP || a == RuleAction::FACE || a == RuleAction::SPIN;
    }
}

void Mission3xRules::earn(MissionStep &out, uint8_t objectives)
{
    const uint8_t met = (uint8_t)(met_ | objectives);
    if (met == met_)
        return;
    met_ = met;
    if (!(met_ & EVIDENCE_BASE))
    {
        out.add(FeedbackKind::SENSE_EXTRA); // kept until the win
        return;
    }
    evidence_ = met_;
    out.add(FeedbackKind::SENSE_STARS, objectiveStars(evidence_));
    if (evidence_ & EVIDENCE_BONUS)
        finish(out);
}

void Mission3xRules::nextScene(MissionStep &out)
{
    scenePos_ = (uint8_t)((scenePos_ + 1) % SCENE_COUNT); // so any three in a row are different scenes
    missed_ = again_ = false;
    out.add(FeedbackKind::SCENE_NEXT, (uint8_t)scene());
}

// 3.4: the action was done; one answer per rule sent.
void Mission3xRules::judgeScene(MissionStep &out)
{
    const RuleAction answer = rule_;
    const uint8_t fits = kFits[(uint8_t)scene()];
    rule_ = RuleAction::NONE;
    if (!(fits & bit(answer)))
    {
        if (!again_)
        {
            missed_ = true;
            streak_ = 0;
        }
        out.add(FeedbackKind::SCENE_WRONG, (uint8_t)scene());
        return;
    }
    if (again_)
    {
        out.add(FeedbackKind::SCENE_SOLVED, countBits(solved_));
        earn(out, EVIDENCE_OTHER);
        nextScene(out);
        return;
    }
    solved_ |= (uint8_t)(1u << (uint8_t)scene());
    streak_ = missed_ ? 0 : (uint8_t)(streak_ + 1);
    out.add(FeedbackKind::SCENE_SOLVED, countBits(solved_));
    if (countBits(solved_) >= cfg::STORY_SCENES)
        earn(out, (uint8_t)(EVIDENCE_BASE | (streak_ >= cfg::STORY_STREAK ? EVIDENCE_BONUS : 0)));
    if (out.done)
        return;
    if (!(met_ & EVIDENCE_OTHER) && countBits(fits) > 1)
    {
        firstIdea_ = answer;
        out.add(FeedbackKind::SENSE_ASK);
        asking_ = true;
    }
    else
    {
        nextScene(out);
    }
}

void Mission3xRules::fired(MissionStep &out)
{
    switch (id_)
    {
    case MissionId::M3_3:
        if (rule_ != RuleAction::STOP)
        {
            out.add(FeedbackKind::RULE_TRIGGERED, 0); // just for fun
            break;
        }
        if (triggers_ < 255)
            triggers_++;
        if (!runWorked_)
        {
            runWorked_ = true;
            if (stopRuns_ < 255)
                stopRuns_++;
        }
        out.add(FeedbackKind::RULE_TRIGGERED, triggers_);
        earn(out, (uint8_t)(EVIDENCE_BASE | (stopRuns_ >= cfg::TEACH_RUNS ? EVIDENCE_OTHER : 0)));
        if (triggers_ >= 2)
        {
            out.add(FeedbackKind::SENSE_ASK);
            asking_ = true;
        }
        break;
    case MissionId::M3_4:
        judgeScene(out);
        break;
    default: // M3_5: counts only while guarding
        if (!guarding_)
            return;
        if (triggers_ < 255)
            triggers_++;
        out.add(FeedbackKind::RULE_TRIGGERED, triggers_);
        if (triggers_ >= cfg::GUARD_WIN)
        {
            plans_ |= bit(rule_);
            earn(out, (uint8_t)(EVIDENCE_BASE | (countBits(plans_) >= cfg::GUARD_PLANS ? EVIDENCE_OTHER : 0)));
        }
        break;
    }
}

MissionStep Mission3xRules::step(Ms now, const Observation &obs)
{
    MissionStep out;
    if (id_ == MissionId::M3_4 && !sceneShown_)
    {
        sceneShown_ = true;
        out.add(FeedbackKind::SCENE_NEXT, (uint8_t)scene());
    }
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
        if (!allowed(e.action))
        {
            out.add(FeedbackKind::RULE_REFUSED, a);
            break;
        }
        rule_ = e.action;
        ruleSent_ = true;
        lastProgress_ = now;
        asking_ = false;
        runWorked_ = false;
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
            lastProgress_ = now;
            if (id_ == MissionId::M3_4)
            {
                again_ = e.yes;
                if (again_)
                    out.add(FeedbackKind::SCENE_NEXT, (uint8_t)scene());
                else
                    nextScene(out);
            }
            else if (e.yes)
            {
                earn(out, EVIDENCE_BONUS);
            }
        }
        break;
    case SenseEvent::Kind::LEAVE:
        if (evidence_)
            finish(out);
        return out;
    case SenseEvent::Kind::NONE:
        break;
    }
    if (out.done)
        return out;

    if (guardRun && guarding_ && triggers_ >= cfg::GUARD_WIN && since(now, guardSince_) >= cfg::GUARD_BONUS_MS)
    {
        earn(out, EVIDENCE_BONUS);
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
