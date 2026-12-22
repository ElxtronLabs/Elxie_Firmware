// Adventure 2 (Card Magic): Missions 2.1-2.6. The rules (adv2::Session) first, then the missions
// through the runner with the fake children and store: unlocks, card events, results, the end of
// an attempt (bonus or leaving), child switches and save trouble.
#include <cstring>
#include <initializer_list>

#include "test_common.h"
#include "adventure2/Adventure2Rules.h"
#include "adventure2/Mission2xCardMagic.h"

using namespace mission::adv2;

// ---- a 4 x 4 grid like the robot's (squares 1..16 from the top left; heading 0 = up)
struct Nav
{
    uint8_t square = kStartSquare, heading = 0;
    bool forward()
    {
        const int row = (square - 1) / 4, col = (square - 1) % 4;
        static const int dr[4] = {-1, 0, 1, 0}, dc[4] = {0, 1, 0, -1};
        const int r = row + dr[heading], c = col + dc[heading];
        if (r < 0 || r > 3 || c < 0 || c > 3) return false;
        square = (uint8_t)(r * 4 + c + 1);
        return true;
    }
    void turn(bool left) { heading = (uint8_t)((heading + (left ? 3 : 1)) % 4); }
};

// Plays a program on the grid as the robot does: a Forward that would leave the mat stops the run.
static CardRun simRun(const uint8_t *prog, uint8_t n, uint8_t stopAfter = 0xFF, uint8_t secret = 0)
{
    CardRun r;
    r.count = n;
    r.secret = secret;
    for (uint8_t i = 0; i < n; i++) r.steps[i] = prog[i];
    Nav nav;
    r.path[r.pathLen++] = nav.square;
    for (uint8_t i = 0; i < n; i++)
    {
        if (i == stopAfter) return r;
        if (prog[i] == FORWARD)
        {
            if (!nav.forward()) { r.offMat = true; return r; }
            r.path[r.pathLen++] = nav.square;
        }
        else if (prog[i] == LEFT || prog[i] == RIGHT)
            nav.turn(prog[i] == LEFT);
        r.done = (uint8_t)(i + 1);
    }
    return r;
}

static Verdict play(Session &s, std::initializer_list<uint8_t> cards, uint8_t stopAfter = 0xFF)
{
    s.clear();
    for (uint8_t c : cards) s.add(c);
    uint8_t p[kMaxSteps];
    const uint8_t n = s.program(p);
    return s.finish(simRun(p, n, stopAfter, s.nextSecret()));
}

// ================================================================ rules
static void rules_building()
{
    Session s;
    s.begin(0);
    CHECK(s.add(BACK) == NOT_ALLOWED && s.add(42) == NOT_ALLOWED);
    for (int i = 0; i < 5; ++i) CHECK(s.add(BEEP) == ADDED);
    CHECK(s.add(SPIN) == FULL);
    CHECK(s.oops() && s.count() == 4 && s.oopsUsed());
    s.clear();
    CHECK(s.count() == 0 && !s.oops());
    for (uint8_t m = 0; m < MSG_COUNT; m++) CHECK(msgBig(m) && msgSmall(m)); // every message has text
}

static void rules_missions()
{
    Session s;
    // 2.1 Dance Party
    s.begin(0);
    CHECK(!play(s, {SPIN, BEEP}).win);
    CHECK(play(s, {SPIN, BEEP, HAPPY}).stars == 1);
    CHECK(play(s, {SPIN, BEEP, LEFT, RIGHT, HAPPY}).stars == 3 && s.bestStars() == 3);
    CHECK(!play(s, {SPIN, BEEP, HAPPY}, 1).win); // stopped early
    // 2.2 Mix It Up
    s.begin(1);
    CHECK(play(s, {BEEP, SPIN, HAPPY}).msg == MSG_MIX_NOW);
    CHECK(play(s, {HAPPY, SPIN, BEEP}).msg == MSG_MIX_OOPS); // mixed, but no Oops yet
    s.clear(); s.add(HAPPY); s.add(SPIN); s.add(SPIN); s.oops(); s.add(BEEP);
    { uint8_t p[kMaxSteps]; const uint8_t n = s.program(p); CHECK(s.finish(simRun(p, n)).stars == 1); }
    CHECK(play(s, {SPIN, HAPPY, BEEP}).stars == 1); // same set again: still one dance
    play(s, {WAIT, BEEP, LIGHTS, HAPPY});
    CHECK(play(s, {HAPPY, LIGHTS, BEEP, WAIT}).stars == 3);
    // 2.3 Find the Cake
    s.begin(2);
    CHECK(play(s, {FORWARD, FORWARD}).msg == MSG_CAKE_MISS);
    CHECK(play(s, {FORWARD, FORWARD, FORWARD}).stars == 1);
    CHECK(play(s, {FORWARD, FORWARD, FORWARD, HAPPY}).stars == 3);
    CHECK(play(s, {FORWARD, FORWARD, FORWARD, FORWARD}).msg == MSG_OFF_MAT);
    // 2.4 Guess Where!: every secret program stays on the mat
    for (uint8_t k = 0; k < kSecrets; ++k)
    {
        uint8_t p[kMaxSteps];
        const uint8_t n = secretProgram(k, p);
        CHECK(simRun(p, n).completed());
    }
    s.begin(3);
    CHECK(s.add(FORWARD) == NOT_NOW);
    Verdict v = play(s, {});
    CHECK(v.askGuess && !v.win && s.nextSecret() == 1);
    CHECK(s.answer(true).stars == 1);
    play(s, {});
    CHECK(s.answer(false).stars == 1); // a wrong guess still played
    play(s, {});
    CHECK(s.answer(true).stars == 3);  // 2 different secrets guessed right
    CHECK(!s.answer(true).win);        // no run to answer
    // 2.5 Catch the Star
    s.begin(4);
    CHECK(play(s, {FORWARD, FORWARD, LEFT, FORWARD}).stars == 1);
    CHECK(play(s, {FORWARD, FORWARD, LEFT, FORWARD}).stars == 1); // same route
    CHECK(play(s, {LEFT, FORWARD, RIGHT, FORWARD, FORWARD}).stars == 3);
    CHECK(!play(s, {FORWARD, FORWARD, RIGHT, FORWARD}).win);
    // 2.6 Dodge the Rock
    s.begin(5);
    CHECK(play(s, {RIGHT, FORWARD, LEFT, FORWARD, FORWARD}).stars == 1);
    CHECK(play(s, {FORWARD, RIGHT, FORWARD, LEFT, FORWARD}).msg == MSG_ROCK_BUMP);
    CHECK(!play(s, {RIGHT, FORWARD, LEFT, FORWARD}).win);
}

// ================================================================ through the runner
struct CardSim : Sim
{
    explicit CardSim(int child = 0) : Sim(child) {}
    void open(MissionId m)
    {
        for (uint8_t i = 0; i < 4; ++i) store.kids[prof.ids[prof.active_]].best[i] = 1; // Adventure 1 done
        for (uint8_t i = 4; i < (uint8_t)m - 1; ++i) store.kids[prof.ids[prof.active_]].best[i] = 1;
        CHECK(run.startAttempt(m, now) == MissionRunner::BeginResult::OK);
        hold(1200, 0, 0);
        CHECK(run.phase() == Phase::RUNNING);
    }
    void event(const CardEvent &e)
    {
        Observation o;
        o.card = e;
        now += 20;
        last = run.step(now, o);
        for (uint8_t i = 0; i < last.feedbackCount; i++) { log.push_back(last.feedback[i]); logT.push_back(now); }
    }
    void card(CardEvent::Kind k, uint8_t code = 0) { CardEvent e; e.kind = k; e.code = code; event(e); }
    void add(std::initializer_list<uint8_t> cards) { for (uint8_t c : cards) card(CardEvent::Kind::ADD, c); }
    std::vector<uint8_t> program;  // kept in step with the mission's replies, as the robot does
    uint8_t secret = 0;
    void follow()
    {
        for (auto &f : log)
            if (f.kind == FeedbackKind::CARD_SECRET) secret = f.arg;
        program.clear();
        for (auto &f : log)
        {
            if (f.kind == FeedbackKind::CARD_ADDED) program.push_back(f.arg);
            else if (f.kind == FeedbackKind::CARD_REMOVED && !program.empty()) program.pop_back();
            else if (f.kind == FeedbackKind::CARDS_CLEARED) program.clear();
        }
    }
    void go(bool secretGame = false, uint8_t stopAfter = 0xFF)
    {
        follow();
        uint8_t p[kMaxSteps];
        uint8_t n = 0;
        if (secretGame) n = secretProgram(secret, p);
        else for (uint8_t c : program) p[n++] = c;
        CardEvent e;
        e.kind = CardEvent::Kind::RUN_DONE;
        e.run = simRun(p, n, stopAfter, secret);
        event(e);
    }
    void answer(bool yes) { CardEvent e; e.kind = CardEvent::Kind::ANSWER; e.yes = yes; event(e); }
    uint8_t lastArg(FeedbackKind k) { uint8_t a = 0xFF; for (auto &f : log) if (f.kind == k) a = f.arg; return a; }
    uint8_t best(MissionId m) { return store.kids[prof.ids[prof.active_]].best[(uint8_t)m - 1]; }
};

static void locked_until_adventure1()
{
    CardSim s;
    CHECK(s.run.startAttempt(MissionId::M2_1, s.now) == MissionRunner::BeginResult::LOCKED);
    for (uint8_t i = 0; i < 3; ++i) s.store.kids[101].best[i] = 1;  // 1.4 still missing
    CHECK(s.run.startAttempt(MissionId::M2_1, s.now) == MissionRunner::BeginResult::LOCKED);
    s.store.kids[101].best[3] = 1;
    CHECK(s.run.startAttempt(MissionId::M2_2, s.now) == MissionRunner::BeginResult::LOCKED); // 2.1 first
    CHECK(s.run.startAttempt(MissionId::M2_1, s.now) == MissionRunner::BeginResult::OK);
    CardSim o(1);  // the other child's Adventure 1 opens nothing for this one
    for (uint8_t i = 0; i < 4; ++i) o.store.kids[101].best[i] = 3;
    CHECK(o.run.startAttempt(MissionId::M2_1, o.now) == MissionRunner::BeginResult::LOCKED);
}

static void dance_win_then_leave()
{
    CardSim s;
    s.open(MissionId::M2_1);
    s.add({SPIN, BEEP, HAPPY});
    CHECK(s.count(FeedbackKind::CARD_ADDED) == 3);
    s.go();
    CHECK(s.lastArg(FeedbackKind::CARD_RESULT) == MSG_DANCE_WIN && s.lastArg(FeedbackKind::CARD_STARS) == 1);
    CHECK(s.run.phase() == Phase::RUNNING && s.best(MissionId::M2_1) == 0); // can still go for the bonus
    s.card(CardEvent::Kind::LEAVE);
    CHECK(s.run.phase() == Phase::COMPLETED && s.count(FeedbackKind::CELEBRATE) == 1);
    CHECK(s.best(MissionId::M2_1) == 1 && s.store.awards(101, MissionId::M2_1) == 1);
    CHECK(s.store.kids[101].evidence[4] == Mission2xCardMagic::EVIDENCE_BASE);
}

static void dance_bonus_ends_at_once()
{
    CardSim s;
    s.open(MissionId::M2_1);
    s.add({SPIN, BEEP});
    s.go();
    CHECK(s.lastArg(FeedbackKind::CARD_RESULT) == MSG_DANCE_MORE && s.count(FeedbackKind::CARD_STARS) == 0);
    s.add({LEFT, RIGHT, HAPPY});
    s.go();
    CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 3 && s.best(MissionId::M2_1) == 3);
    CHECK(s.store.kids[101].evidence[4] == (Mission2xCardMagic::EVIDENCE_BASE | Mission2xCardMagic::EVIDENCE_BONUS));
    CHECK(s.store.kids[102].best[4] == 0); // the other child has nothing
}

static void leave_without_a_win_saves_nothing()
{
    CardSim s;
    s.open(MissionId::M2_3);
    s.add({FORWARD, FORWARD});
    s.go();
    CHECK(s.lastArg(FeedbackKind::CARD_RESULT) == MSG_CAKE_MISS);
    s.card(CardEvent::Kind::LEAVE);
    CHECK(s.run.phase() == Phase::RUNNING); // nothing to save: the robot cancels
    s.run.cancel(s.now);
    CHECK(s.run.phase() == Phase::CANCELLED && s.store.commits == 0 && s.best(MissionId::M2_3) == 0);
}

static void card_replies()
{
    CardSim s;
    s.open(MissionId::M2_2);
    s.card(CardEvent::Kind::OOPS);
    CHECK(s.lastArg(FeedbackKind::CARD_REFUSED) == REFUSED_EMPTY);
    s.add({BACK});
    CHECK(s.lastArg(FeedbackKind::CARD_REFUSED) == REFUSED_NOT_ALLOWED);
    s.add({BEEP, SPIN, HAPPY, WAIT, LIGHTS, SPIN});
    CHECK(s.lastArg(FeedbackKind::CARD_REFUSED) == REFUSED_FULL && s.count(FeedbackKind::CARD_ADDED) == 5);
    s.card(CardEvent::Kind::OOPS);
    CHECK(s.lastArg(FeedbackKind::CARD_REMOVED) == LIGHTS);
    s.card(CardEvent::Kind::CLEAR);
    s.follow();
    CHECK(s.count(FeedbackKind::CARDS_CLEARED) == 1 && s.program.empty());
    // the mix itself: a dance, then the same cards reordered (Oops was used above)
    s.add({BEEP, SPIN, HAPPY});
    s.go();
    CHECK(s.lastArg(FeedbackKind::CARD_RESULT) == MSG_MIX_NOW);
    s.card(CardEvent::Kind::CLEAR);
    s.add({HAPPY, SPIN, BEEP});
    s.go();
    CHECK(s.lastArg(FeedbackKind::CARD_RESULT) == MSG_MIX_WIN && s.lastArg(FeedbackKind::CARD_STARS) == 1);
}

static void guess_where()
{
    CardSim s;
    s.open(MissionId::M2_4);
    CHECK(s.count(FeedbackKind::CARD_SECRET) == 1 && s.lastArg(FeedbackKind::CARD_SECRET) == 0);
    s.add({FORWARD});
    CHECK(s.lastArg(FeedbackKind::CARD_REFUSED) == REFUSED_NOT_NOW);
    s.go(true);
    CHECK(s.count(FeedbackKind::CARD_ASK) == 1 && s.lastArg(FeedbackKind::CARD_SECRET) == 1);
    s.answer(true);
    CHECK(s.lastArg(FeedbackKind::CARD_RESULT) == MSG_GUESS_YES && s.run.phase() == Phase::RUNNING);
    s.go(true);
    s.answer(true);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M2_4) == 3);
}

static void routes_on_the_grid()
{
    CardSim a;
    a.open(MissionId::M2_5);
    a.add({FORWARD, FORWARD, LEFT, FORWARD});
    a.go();
    CHECK(a.lastArg(FeedbackKind::CARD_RESULT) == MSG_STAR_WIN);
    a.card(CardEvent::Kind::CLEAR);
    a.add({LEFT, FORWARD, RIGHT, FORWARD, FORWARD});
    a.go();
    CHECK(a.run.phase() == Phase::COMPLETED && a.best(MissionId::M2_5) == 3);

    CardSim r;
    r.open(MissionId::M2_6);
    r.add({FORWARD, RIGHT, FORWARD, LEFT, FORWARD});
    r.go();
    CHECK(r.lastArg(FeedbackKind::CARD_RESULT) == MSG_ROCK_BUMP);
    r.card(CardEvent::Kind::CLEAR);
    r.add({RIGHT, FORWARD, LEFT, FORWARD, FORWARD});
    r.go();
    CHECK(r.lastArg(FeedbackKind::CARD_RESULT) == MSG_ROCK_WIN && r.run.phase() == Phase::RUNNING);
    r.card(CardEvent::Kind::LEAVE);
    CHECK(r.run.phase() == Phase::COMPLETED && r.best(MissionId::M2_6) == 1);
    // 2.6 is Adventure 2's checkride
    ProgressView v;
    r.store.read(101, 1, v);
    CHECK(progression::isCheckride(MissionId::M2_6) && progression::unlocked(MissionId::M3_1, v.bestStars));
}

static void child_switch_and_save_trouble()
{
    // switch during play: the attempt is cancelled, nothing is saved for either child
    CardSim s;
    s.open(MissionId::M2_1);
    s.add({SPIN, BEEP, HAPPY});
    s.go();
    s.prof.active_ = 1;
    s.tick(0, 0);
    CHECK(s.run.phase() == Phase::CANCELLED && s.store.commits == 0);
    // switch while saving: the result settles for the child who earned it, without celebrating
    CardSim t;
    t.store.pendingCalls = 10;
    t.open(MissionId::M2_1);
    t.add({SPIN, BEEP, LEFT, RIGHT, HAPPY});
    t.go();
    CHECK(t.run.phase() == Phase::EVALUATING);
    t.prof.active_ = 1;
    t.hold(400, 0, 0);
    CHECK(t.run.phase() == Phase::COMPLETED && t.store.kids[101].best[4] == 3 && t.store.kids[102].best[4] == 0);
    CHECK(t.count(FeedbackKind::CELEBRATE) == 0);
    // a save that fails: no stars, the child is told
    CardSim u;
    u.store.failNext = 1;
    u.open(MissionId::M2_1);
    u.add({SPIN, BEEP, LEFT, RIGHT, HAPPY});
    u.go();
    CHECK(u.run.phase() == Phase::FAILED && u.count(FeedbackKind::SAVE_PROBLEM) == 1 && u.best(MissionId::M2_1) == 0);
}

void run_adventure2_tests()
{
    rules_building();
    rules_missions();
    locked_until_adventure1();
    dance_win_then_leave();
    dance_bonus_ends_at_once();
    leave_without_a_win_saves_nothing();
    card_replies();
    guess_where();
    routes_on_the_grid();
    child_switch_and_save_trouble();
}
