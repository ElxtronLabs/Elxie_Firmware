#ifndef MISSION_3X_RULES_H
#define MISSION_3X_RULES_H

#include "../Mission.h"

namespace mission
{
// Missions 3.3 Teach ELXIE to Stop, 3.4 Silly Rules and 3.5 Treasure Guard (Game Guide section 5).
// The child builds the rule "IF something is in front THEN <action>" (robot menu, or later the app)
// and ELXIE runs it by itself (robot side: src/blocks/bat_ears). The robot reports RULE_SET when a
// rule is sent and RULE_FIRED each time the rule's action was done.
//
//   RULE_SET     -> RULE_OK (arg: action), or RULE_REFUSED in 3.3 for anything but STOP.
//   RULE_FIRED   counts only for the accepted rule's action, and only when the robot says it was
//                performed -> RULE_TRIGGERED (arg below); a blocked action -> RULE_BLOCKED, no count.
//   3.3  arg = triggers. ★ the first trigger. From the second on: SENSE_ASK "a different thing?";
//        bonus when the child answers yes.
//   3.4  arg = different actions other than STOP that have triggered (STOP does not count).
//        ★ the first one; bonus: all three (BEEP, FACE, SPIN).
//   3.5  a guard is ELXIE running the rule (obs.selfDriving) without a break; a new rule or a break
//        starts a new guard. arg = triggers in this guard. ★ GUARD_WIN triggers in one guard;
//        bonus: that guard also lasted GUARD_BONUS_MS.
//   SENSE_STARS (arg: stars so far) whenever the stars go up. The bonus ends the attempt; LEAVE ends it
//   with ★ (none: cancelled). The second star (another approach) is not defined yet, never awarded.
//   HINT_NUDGE (arg 0) after HINT_NUDGE_MS without a rule being sent.
// Evidence bits: BASE, BONUS.
class Mission3xRules : public Mission
{
public:
    static constexpr uint8_t EVIDENCE_BASE = OBJECTIVE_COMPLETION;
    static constexpr uint8_t EVIDENCE_BONUS = OBJECTIVE_BONUS;

    explicit Mission3xRules(MissionId id) : id_(id) {}
    MissionId id() const override { return id_; }
    void begin(Ms now, uint32_t seed, uint16_t saved) override;
    MissionStep step(Ms now, const Observation &obs) override;

private:
    void finish(MissionStep &out) const;
    void earn(MissionStep &out, uint8_t objective);
    void fired(MissionStep &out);
    MissionId id_;
    RuleAction rule_ = RuleAction::NONE;
    uint8_t evidence_ = 0; // objectives met in this attempt
    uint8_t triggers_ = 0;   // 3.3: all triggers; 3.5: triggers in this guard
    uint8_t tried_ = 0;      // 3.4: bit per action (1 << action) that triggered
    bool asking_ = false;
    bool guarding_ = false;
    Ms guardSince_ = 0;
    bool nudged_ = false;
    bool ruleSent_ = false;
    Ms lastProgress_ = 0;
};
} // namespace mission

#endif // MISSION_3X_RULES_H
