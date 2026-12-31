#ifndef RULE_MISSION_VIEW_H
#define RULE_MISSION_VIEW_H

#include <stdint.h>

#include "MissionTypes.h"

// Missions 3.3-3.5 as the app sees them (contracts/product/MISSION_RULES.md). Filled by the robot side
// (src/blocks/bat_ears), sent by ProductProtocol. The order of every enum is the contract's.
namespace mission
{
enum class RulePlayer : uint8_t { NONE, APP, REMOTE };
enum class RulePhase : uint8_t { INVITING, PICKING, RUNNING, WAITING, RESULT, ASKING, SAVING, DONE, ENDED };
enum class RuleWait : uint8_t { NONE, TOO_CLOSE, NOBODY_THERE, LIFTED, STOPPED, APP_LOST };
enum class RuleNote : uint8_t
{
    NONE, RULE_ACCEPTED, RULE_REFUSED, WORKED, JUST_FOR_FUN, BLOCKED, SCENE_SOLVED, SCENE_WRONG, KEEP_CLEAR,
    STAR_LATER, STAR_EARNED, SAVE_FAILED
};
enum class RuleInput : uint8_t { GO_ON, CHANGE_RULE, YES, NO, LEAVE };

struct RuleMissionView
{
    uint32_t attemptId = 0;
    MissionId missionId = MissionId::NONE;
    uint16_t seq = 0;
    RulePlayer player = RulePlayer::NONE;
    RulePhase phase = RulePhase::INVITING;
    RuleAction rule = RuleAction::NONE; // NONE: no rule yet
    int8_t scene = -1;                  // Scene; -1: not 3.4
    bool anotherIdea = false;
    uint8_t count = 0;
    uint8_t goal = 1;
    uint8_t stars = 0;
    bool guarding = false; // guardMs is valid
    uint32_t guardMs = 0;
    RuleWait wait = RuleWait::NONE;
    RuleNote note = RuleNote::NONE;

    // Worth telling the app? The guard clock alone is not: the app counts on by itself.
    bool sameAs(const RuleMissionView &o) const
    {
        return attemptId == o.attemptId && missionId == o.missionId && player == o.player && phase == o.phase &&
               rule == o.rule && scene == o.scene && anotherIdea == o.anotherIdea && count == o.count &&
               goal == o.goal && stars == o.stars && guarding == o.guarding && wait == o.wait;
    }
};
} // namespace mission

#endif // RULE_MISSION_VIEW_H
