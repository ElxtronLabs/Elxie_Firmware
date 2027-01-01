#ifndef MISSION_TYPES_H
#define MISSION_TYPES_H

#include <stdint.h>

// Types shared by the mission engine. Pure C++ (no Arduino, no transport, no storage, no motors):
// time comes in as a monotonic millisecond count and the world as typed observations.
// See docs/firmware/MISSION_ENGINE.md.

namespace mission
{
typedef uint32_t Ms;
inline Ms since(Ms now, Ms then) { return now - then; } // wrap-safe

// Missions are numbered 1..22 in play order: 1.1 = 1 ... 1.4 = 4, 2.1 = 5 ... 2.6 = 10,
// 3.1 = 11 ... 3.5 = 15, 4.1 = 16 ... 4.7 = 22 (Game Guide).
enum class MissionId : uint8_t
{
    NONE = 0,
    M1_1 = 1, M1_2, M1_3, M1_4,
    M2_1, M2_2, M2_3, M2_4, M2_5, M2_6,
    M3_1, M3_2, M3_3, M3_4, M3_5,
    M4_1, M4_2, M4_3, M4_4, M4_5, M4_6, M4_7
};
constexpr uint8_t MISSION_COUNT = 22;

// The three objectives of every mission, one star each (evidence bits, also the wire's three marks).
// Stars are never set on their own: they are the number of distinct objectives earned.
constexpr uint8_t OBJECTIVE_COMPLETION = 1;
constexpr uint8_t OBJECTIVE_ANOTHER = 2; // "another approach", the second star
constexpr uint8_t OBJECTIVE_BONUS = 4;
constexpr uint8_t OBJECTIVE_MASK = OBJECTIVE_COMPLETION | OBJECTIVE_ANOTHER | OBJECTIVE_BONUS;
constexpr uint8_t objectiveStars(uint32_t evidence)
{
    return (uint8_t)((evidence & 1) + ((evidence >> 1) & 1) + ((evidence >> 2) & 1));
}
// What one attempt can produce: a mission is always completed before anything counts.
constexpr bool validObjectives(uint8_t evidence)
{
    return (evidence & OBJECTIVE_COMPLETION) && !(evidence & ~OBJECTIVE_MASK);
}

// Who, on which robot generation, did which mission, in which attempt. Immutable once begun.
struct AttemptKey
{
    uint32_t robotId = 0;
    uint32_t generation = 0;
    uint32_t profileId = 0;
    uint32_t attemptId = 0;
    MissionId missionId = MissionId::NONE;

    bool operator==(const AttemptKey &o) const
    {
        return robotId == o.robotId && generation == o.generation && profileId == o.profileId &&
               attemptId == o.attemptId && missionId == o.missionId;
    }
    bool operator!=(const AttemptKey &o) const { return !(*this == o); }
};

// Adventure 2 (Card Magic): one program run on the grid mat, as the robot executed it.
// Squares 1..16 from the top left; every run starts on square 14 facing up.
constexpr uint8_t CARD_PROGRAM_MAX = 5; // the program strip holds 5 cards
struct CardRun
{
    uint8_t steps[CARD_PROGRAM_MAX] = {}; // card codes of the program that was started
    uint8_t count = 0;
    uint8_t done = 0;                   // steps that finished (== count: ran to the end)
    uint8_t path[CARD_PROGRAM_MAX + 1] = {}; // start square, then one per finished Forward
    uint8_t pathLen = 0;
    bool offMat = false;                // stopped because a Forward would leave the mat
    uint8_t secret = 0;                 // 2.4: which secret program ran
    bool completed() const { return count > 0 && done == count && !offMat; }
    uint8_t finalSquare() const { return pathLen ? path[pathLen - 1] : 0; }
};

// Adventure 2: what the child did with the cards since the last step (one event per step).
// Other missions always see NONE.
struct CardEvent
{
    enum class Kind : uint8_t
    {
        NONE,
        ADD,      // code: an action card went in
        OOPS,     // remove the last card
        CLEAR,    // remove all cards
        RUN_DONE, // run: the program ran (or stopped)
        ANSWER,   // yes: 2.4 "was your guess right?"
        LEAVE     // the child left the mission: finish with the stars earned so far
    };
    Kind kind = Kind::NONE;
    uint8_t code = 0;
    bool yes = false;
    CardRun run;
};

// Adventure 3 (ELXIE Can See!): the THEN part of the child's rule "IF something is in front THEN ...".
enum class RuleAction : uint8_t
{
    NONE = 0,
    STOP = 1,
    BEEP = 2,
    FACE = 3, // a surprised face
    SPIN = 4,
    BACK = 5,  // rolls backward for a second
    HAPPY = 6, // a happy show
    GO = 7     // rolls on (3.4 only)
};
constexpr uint8_t RULE_ACTION_MAX = 7;

// Mission 3.4 (Silly Rules): the scenes of the story. The child acts them out in front of ELXIE.
enum class Scene : uint8_t
{
    MONSTER = 0,
    ROCK = 1,
    FRIEND = 2,
    CAT = 3,
    CLEAR_ROAD = 4 // nothing in front: ELXIE rolls a while, then does the action
};
constexpr uint8_t SCENE_COUNT = 5;

// Adventure 3: what the child did, or what ELXIE's rule did, since the last step (one per step).
// Other missions always see NONE.
struct SenseEvent
{
    enum class Kind : uint8_t
    {
        NONE,
        RULE_SET,   // action: the child sent a rule (robot menu or app)
        RULE_FIRED, // action: ELXIE saw something in front and did the rule's action (see performed)
        ANSWER,     // yes: "did you use a different thing?" (3.4: "another idea?")
        LEAVE       // the child left the mission: finish with the stars earned so far
    };
    Kind kind = Kind::NONE;
    RuleAction action = RuleAction::NONE;
    bool yes = false;
    // RULE_FIRED: the action was carried out to the end. False: it was blocked or cut short (a spin
    // held by the cliff guard, or stopped by a safety stop); it earns nothing.
    bool performed = true;
};

// Adventure 4 (Road Builders): ELXIE follows a road by itself; the robot side reports each run.
enum class RoadEnd : uint8_t
{
    NONE = 0,
    LOST = 1,    // the line was gone (ELXIE left the road, or was lifted off it): "I'm lost"
    FINISH = 2,  // ELXIE stopped on the finish pad (most line sensors on black)
    STOPPED = 3, // the child stopped it (remote B)
    SAFETY = 4,  // a safety stop (A+B, tilt, edge, remote gone)
    BLOCKED = 5  // something came in front: ELXIE stopped for it (4.1 roadblock, 4.7 toll gate)
};

// Adventure 4: one event per step. Other missions always see NONE.
struct RoadEvent
{
    enum class Kind : uint8_t
    {
        NONE,
        START,  // a run started (speed: 1 slow, 2 medium, 3 fast)
        END,    // the run ended (end, followMs = how long it followed the line)
        ANSWER, // yes: "a different spot?" / "a different fix?"
        LEAVE   // the child left the mission: finish with the stars earned so far
    };
    Kind kind = Kind::NONE;
    uint8_t speed = 0;
    RoadEnd end = RoadEnd::NONE;
    uint32_t followMs = 0;
    bool yes = false;
};

// Adventure 4, live while a run goes on (following = true).
struct RoadState
{
    bool following = false; // ELXIE is following the line by itself
    uint8_t speed = 0;      // 1 slow, 2 medium, 3 fast
    int32_t turnDeg = 0;    // gyro heading change since the run started (signed, not wrapped)
    uint8_t curves = 0;     // curves driven in this run (turns of CURVE_MIN_DEG or more)
    uint8_t marks = 0;      // strips of tape across the road driven over in this run: the start line of a circle
    bool crossing = false;  // over one now: it counts when it is behind
};

// What the robot observed since the last step. Wheel values are what the motion gate let through
// (-255..255), not what the stick asked for: a rejected command earns nothing.
struct Observation
{
    int16_t leftOut = 0;
    int16_t rightOut = 0;
    bool yawValid = false;   // gyro available and fresh
    int16_t yawRateDps = 0;  // degrees per second, positive = turning left (counter-clockwise)
    bool touch = false;      // head touch pad pressed
    int16_t distanceCm = -1; // front distance sensor in cm; <= 0 = no echo
    bool bump = false;       // sudden motion felt by the IMU
    CardEvent card;          // Adventure 2 only
    // Adventure 3 only: ELXIE's own behaviour is running (it drives, freezes or guards by itself;
    // the wheel values are then its own). False while it waits, asks or the child edits a rule.
    bool selfDriving = false;
    SenseEvent sense;        // Adventure 3 only
    RoadState road;          // Adventure 4 only
    RoadEvent roadEvent;     // Adventure 4 only
};

enum class Phase : uint8_t
{
    IDLE,       // no attempt
    PREPARING,  // ELXIE introduces the mission
    RUNNING,    // the child plays
    EVALUATING, // outcome submitted, waiting for the durable commit
    COMPLETED,  // committed
    CANCELLED,  // unfinished work invalidated
    FAILED      // the outcome could not be saved
};

enum class FeedbackKind : uint8_t
{
    INVITE,       // arg: mission id
    ACTION_SEEN,  // arg: action id of the mission
    HINT_NUDGE,   // arg: the action the child has not done yet
    HINT_EXAMPLE, // arg: the same action, shown as an example
    CELEBRATE,    // arg: the child's stars for the mission after the save (1..3)
    SAVE_PROBLEM,
    SIGNAL_GO,        // 1.2: the green signal
    SIGNAL_STOP,      // 1.2: the red signal
    ROUND_CLEAN,      // 1.2: arg = clean rounds so far
    ROUND_MISS_GO,    // 1.2: did not drive on GO; arg = clean rounds so far
    ROUND_MISS_STOP,  // 1.2: did not stop on STOP; arg = clean rounds so far
    PARK_OK,          // 1.3: a clean park; arg = parks so far (1 or 2)
    PARK_BUMP,        // 1.3: bumped the wall; park again gently
    DRIVE_LIGHT,      // 1.3, 1.4: strip state, sent every step; arg = LIGHT_* below
    DELIVERY_SHORT,   // 1.4: stopped before the set distance
    DELIVERY_LONG,    // 1.4: went past the set distance
    DELIVERY_OK,      // 1.4: delivered; arg = 1 for a gentle stop, 0 otherwise
    DELIVERY_CUE,     // 1.4: play the Happy lights now (stop, then carry on)
    DELIVERY_CUE_STOP, // 1.4: stopped in time for them; the same delivery goes on
    // Adventure 2 (Card Magic)
    CARD_ADDED,       // arg: card code, now in the program
    CARD_REFUSED,     // arg: adv2::Refusal
    CARD_REMOVED,     // arg: card code removed by Oops
    CARDS_CLEARED,
    CARD_SECRET,      // 2.4: arg = secret program to run on the next GO
    CARD_RESULT,      // arg: adv2::Msg (what the run showed)
    CARD_ASK,         // 2.4: ask "was your guess right?"
    CARD_STARS,       // arg: stars earned so far in this attempt (1..3)
    // Adventure 3 (ELXIE Can See!)
    SENSE_SEEN,       // 3.1: saw something and stopped in time; arg = times so far
    SENSE_TOO_CLOSE,  // 3.1 / 3.2: it appeared too close, too late to stop in time
    FREEZE_OK,        // 3.2: a round frozen correctly; arg = round (1..6)
    FREEZE_MISS,      // 3.2: a round missed; arg = round (1..6)
    FREEZE_GAME,      // 3.2: a game of 6 rounds ended; arg = correct rounds
    RULE_OK,          // 3.3-3.5: the rule is accepted and runs; arg = RuleAction
    RULE_REFUSED,     // not a command of this mission, or (3.4, another idea) the answer already given; arg = RuleAction
    RULE_TRIGGERED,   // the rule fired and counted; arg = the mission's count (see Mission3xRules)
    RULE_BLOCKED,     // the rule fired but its action was blocked or cut short; arg = RuleAction
    SCENE_NEXT,       // 3.4: the scene to play now; arg = Scene
    SCENE_SOLVED,     // 3.4: the action fits the scene; arg = different scenes solved so far
    SCENE_WRONG,      // 3.4: it does not fit, the same scene again; arg = Scene
    SENSE_ASK,        // ask "did you use a different thing?" / 3.4 "another idea?" (pat = yes)
    SENSE_EXTRA,      // the second star's goal is met, but the first star is still to win
    SENSE_STARS,      // arg: stars earned so far in this attempt (1..3)
    // Adventure 4 (Road Builders)
    ROAD_GOAL,        // the run reached the mission's goal (4.1: followed long enough); arg = seconds
    ROAD_LAP,         // 4.2 / 4.5 / 4.6: a lap done in this run; arg = laps in this run
    ROAD_FINISH,      // a run reached the finish pad and counted; arg = seconds followed
    ROAD_LOST,        // a run ended lost and it counted (4.1 lost check, 4.4 broken road, 4.5/4.6 too fast); arg = speed
    ROAD_TRY,         // a run ended without progress; arg = RoadEnd
    ROAD_ASK,         // ask "a different spot?" (4.1) / "a different fix?" (4.4): pat = yes
    ROAD_EXTRA,       // the second star's goal is met, but the first star is still to win
    ROAD_BLOCK,       // 4.1 / 4.7: stopped for something in front and it counts; go on with a pat
    ROAD_STARS        // arg: stars earned so far in this attempt (1..3)
};

// DRIVE_LIGHT args: 0..LIGHT_FLASH_MAX = green flash level (0 slowest, nearer the goal = faster),
// then solid green (goal reached), then yellow flash (past the goal).
constexpr uint8_t LIGHT_FLASH_MAX = 7;
constexpr uint8_t LIGHT_SOLID = 8;
constexpr uint8_t LIGHT_YELLOW = 9;

struct Feedback
{
    FeedbackKind kind = FeedbackKind::INVITE;
    uint8_t arg = 0;
};

// What a step asks the robot to do. Missions never drive: they watch the child drive (in Adventure 3,
// they watch what ELXIE's own behaviour did).
struct StepResult
{
    static constexpr uint8_t MAX_FEEDBACK = 6; // the last step of a mission plus CELEBRATE must fit
    Phase phase = Phase::IDLE;
    bool manualDriveAllowed = false; // the remote may drive (only while RUNNING)
    bool stopMotion = false;         // stop the wheels now
    // 0 = Free Ride defaults. Otherwise the mission needs to drive closer to an obstacle than Free
    // Ride allows: forward is still blocked by the gate, at this distance, with no automatic back-off.
    uint8_t obstacleStopCm = 0;
    uint8_t obstacleClearCm = 0;
    uint8_t stars = 0;               // objectives met in this attempt, valid in COMPLETED
    uint8_t feedbackCount = 0;
    Feedback feedback[MAX_FEEDBACK];

    void add(FeedbackKind kind, uint8_t arg = 0)
    {
        if (feedbackCount < MAX_FEEDBACK)
        {
            feedback[feedbackCount].kind = kind;
            feedback[feedbackCount].arg = arg;
            feedbackCount++;
        }
    }
};
} // namespace mission

#endif // MISSION_TYPES_H
