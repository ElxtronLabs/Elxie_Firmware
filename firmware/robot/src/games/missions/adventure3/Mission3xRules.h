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
//   RULE_SET     -> RULE_OK (arg: action), or RULE_REFUSED for a command the mission does not have.
//   RULE_FIRED   counts only for the accepted rule's action, and only when the robot says it was
//                performed; a blocked action -> RULE_BLOCKED, no count.
//   3.3  every action but GO runs, only STOP counts: RULE_TRIGGERED (arg: STOP triggers, 0 = another
//        action, just for fun). ★ the first STOP. Second star: STOP worked in TEACH_RUNS separate runs
//        (a run starts with RULE_SET). From the second STOP on: SENSE_ASK "a different thing?";
//        bonus when the child answers yes.
//   3.4  a story: SCENE_NEXT (arg: Scene), the child picks the action that fits and acts the scene out.
//        The action fits -> SCENE_SOLVED (arg: different scenes solved), else SCENE_WRONG and the same
//        scene again. ★ STORY_SCENES different scenes. After a scene with two good answers: SENSE_ASK
//        "another idea?"; yes plays it again, and the other good answer earns the second star (the first
//        answer again is RULE_REFUSED). Bonus: STORY_STREAK scenes in a row right on the first try; the
//        extra round for another idea neither counts for the row nor breaks it.
//   3.5  a guard is ELXIE running the rule (obs.selfDriving) without a break; a new rule or a break
//        starts a new guard. RULE_TRIGGERED arg = triggers in this guard. ★ GUARD_WIN triggers in one
//        guard; second star: that with GUARD_PLANS different actions; bonus: a guard with GUARD_WIN
//        triggers also lasted GUARD_BONUS_MS.
//   SENSE_STARS (arg: stars so far) whenever the stars go up. A second star's goal met before ★ is
//   remembered (SENSE_EXTRA) and awarded together with ★. The bonus ends the attempt; LEAVE ends it with
//   the stars so far (none: cancelled).
//   HINT_NUDGE (arg 0) after HINT_NUDGE_MS without a rule being sent.
// Evidence bits: BASE, OTHER, BONUS.
class Mission3xRules : public Mission
{
public:
    static constexpr uint8_t EVIDENCE_BASE = OBJECTIVE_COMPLETION;
    static constexpr uint8_t EVIDENCE_OTHER = OBJECTIVE_ANOTHER;
    static constexpr uint8_t EVIDENCE_BONUS = OBJECTIVE_BONUS;

    explicit Mission3xRules(MissionId id) : id_(id) {}
    MissionId id() const override { return id_; }
    void begin(Ms now, uint32_t seed, uint16_t saved) override;
    MissionStep step(Ms now, const Observation &obs) override;

private:
    void finish(MissionStep &out) const;
    bool allowed(RuleAction a) const;
    void earn(MissionStep &out, uint8_t objectives);
    void fired(MissionStep &out);
    void judgeScene(MissionStep &out);
    void nextScene(MissionStep &out);
    Scene scene() const { return order_[scenePos_]; }
    MissionId id_;
    RuleAction rule_ = RuleAction::NONE;
    uint8_t met_ = 0;        // objectives met, also before the win
    uint8_t evidence_ = 0;   // objectives earned in this attempt (always with the win)
    uint8_t triggers_ = 0;   // 3.3: all STOP triggers; 3.5: triggers in this guard
    bool runWorked_ = false; // 3.3: STOP worked in this run
    uint8_t stopRuns_ = 0;   // 3.3: runs in which STOP worked
    uint8_t plans_ = 0;      // 3.5: bit per action (1 << action) that won a guard
    // 3.4
    Scene order_[SCENE_COUNT] = {}; // a different order per attempt, then round again
    uint8_t scenePos_ = 0;
    bool sceneShown_ = false;
    uint8_t solved_ = 0;     // bit per scene
    uint8_t streak_ = 0;     // scenes in a row solved on the first try
    bool missed_ = false;    // this scene had a wrong answer
    bool again_ = false;     // playing this scene again for another idea
    RuleAction firstIdea_ = RuleAction::NONE; // ... and the answer that solved it
    bool asking_ = false;
    bool guarding_ = false;
    Ms guardSince_ = 0;
    bool nudged_ = false;
    bool ruleSent_ = false;
    Ms lastProgress_ = 0;
};
} // namespace mission

#endif // MISSION_3X_RULES_H
