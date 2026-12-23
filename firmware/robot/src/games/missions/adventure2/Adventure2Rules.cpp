#include "Adventure2Rules.h"

namespace mission
{
namespace adv2
{

static const MissionInfo kInfo[kMissions] = {
    {"2.1", "Dance Party", "dance: 3+ cards", true},
    {"2.2", "Mix It Up", "change the order", true},
    {"2.3", "Find the Cake", "cake: 3 ahead", true},
    {"2.4", "Guess Where!", "guess, then GO", false},
    {"2.5", "Catch the Star", "star: 2 up, 1 left", true},
    {"2.6", "Dodge the Rock", "target: 1 up,1 right", true},
};

const MissionInfo &info(uint8_t index) { return kInfo[index < kMissions ? index : 0]; }

bool isStep(uint8_t code) { return code >= FORWARD && code <= HAPPY; }
bool allowed(uint8_t code) { return isStep(code) && code != BACK; }

const char* stepName(uint8_t code) {
  static const char* const kNames[] = {"Forward", "Back", "Turn left", "Turn right", "Spin",
                                       "Wait",    "Beep", "Lights",    "Happy"};
  return isStep(code) ? kNames[code - FORWARD] : "?";
}

static const char *const kMsg[MSG_COUNT][2] = {
    {"", ""},
    {"Oops!", "off the mat"}, {"Stopped", "try again"},
    {"Nice!", "now use 3 cards"}, {"Great dance!", "swap one card"}, {"New dance!", "now try 5 cards"},
    {"Super dance!", "5-card dance!"},
    {"Nice!", "use 2+ cards"}, {"Now mix it!", "same cards, new order"}, {"Mixed!", "now try Oops"},
    {"Order matters!", "mix another dance"}, {"5-card mix!", "mix another dance"},
    {"Two dances!", "you mixed 2 dances"},
    {"Not the cake", "count the squares"}, {"Yummy cake!", "end with Happy"}, {"Yummy cake!", "Happy first too?"},
    {"Yummy cake!", "Happy both ends!"},
    {"Was it right?", "yes: pat me or GO"}, {"Good try!", "try the next plan"}, {"You got it!", "guess the next: GO"},
    {"Mind reader!", "2 secrets guessed"},
    {"No star", "try again"}, {"Use a turn", "try again"}, {"Star caught!", "find another route"},
    {"Facing up!", "find another route"},
    {"Two routes!", "great planning"},
    {"Bump! Rock!", "go around it"}, {"Not there", "find the target"}, {"Rock dodged!", "end with a party"},
    {"Party time!", "try another party"}, {"New party!", "Adventure 2 done!"},
};
const char *msgBig(uint8_t msg) { return kMsg[msg < MSG_COUNT ? msg : 0][0]; }
const char *msgSmall(uint8_t msg) { return kMsg[msg < MSG_COUNT ? msg : 0][1]; }

uint8_t secretProgram(uint8_t index, uint8_t* out) {
  // 14 up: A ends on 11, B on 5, C on 5 by another way (all on the mat)
  static const uint8_t A[] = {FORWARD, RIGHT, FORWARD};
  static const uint8_t B[] = {FORWARD, FORWARD, LEFT, FORWARD};
  static const uint8_t C[] = {LEFT, FORWARD, RIGHT, FORWARD, FORWARD};
  const uint8_t* p = index % kSecrets == 0 ? A : (index % kSecrets == 1 ? B : C);
  const uint8_t n = index % kSecrets == 0 ? sizeof A : (index % kSecrets == 1 ? sizeof B : sizeof C);
  for (uint8_t i = 0; i < n; ++i) out[i] = p[i];
  return n;
}

void Session::begin(uint8_t index, uint16_t saved, uint32_t seed) {
  *this = Session();
  index_ = index < kMissions ? index : 0;
  memory_ = saved;
  secret_ = (uint8_t)(seed % kSecrets);
}

AddResult Session::add(uint8_t code) {
  if (!info(index_).childProgram) return NOT_NOW;
  if (!allowed(code)) return NOT_ALLOWED;
  if (count_ >= kMaxSteps) return FULL;
  steps_[count_++] = code;
  return ADDED;
}

bool Session::oops() {
  if (!count_) return false;
  --count_;
  oopsUsed_ = true;
  return true;
}

void Session::clear() { count_ = 0; }

uint8_t Session::program(uint8_t* out) const {
  if (!info(index_).childProgram) return secretProgram(secret_, out);
  for (uint8_t i = 0; i < count_; ++i) out[i] = steps_[i];
  return count_;
}

bool Session::sameSeq(const uint8_t* a, uint8_t na, const uint8_t* b, uint8_t nb) {
  if (na != nb) return false;
  for (uint8_t i = 0; i < na; ++i)
    if (a[i] != b[i]) return false;
  return true;
}

bool Session::sameCards(const uint8_t* a, uint8_t na, const uint8_t* b, uint8_t nb) {
  if (na != nb) return false;
  uint8_t ca[HAPPY + 1] = {}, cb[HAPPY + 1] = {};
  for (uint8_t i = 0; i < na; ++i) {
    if (a[i] > HAPPY || b[i] > HAPPY) return false;
    ++ca[a[i]];
    ++cb[b[i]];
  }
  for (uint8_t i = 0; i <= HAPPY; ++i)
    if (ca[i] != cb[i]) return false;
  return true;
}

bool Session::sameDance(uint16_t packed, const uint8_t* steps) {
  const uint8_t first[3] = {(uint8_t)(packed >> 8 & 15), (uint8_t)(packed >> 4 & 15), (uint8_t)(packed & 15)};
  return sameCards(first, 3, steps, 3);
}

Verdict Session::result(uint8_t evidence, uint8_t msg) {
  Verdict v;
  v.win = evidence != 0;
  v.evidence = evidence;
  v.stars = objectiveStars(evidence);
  evidence_ |= evidence;
  v.msg = msg;
  return v;
}

Verdict Session::finish(const CardRun& r) {
  if (r.offMat) return result(0, MSG_OFF_MAT);
  if (!r.completed()) return result(0, MSG_STOPPED);
  const uint8_t end = r.pathLen ? r.finalSquare() : kStartSquare;
  const uint8_t last = r.steps[r.count - 1];
  bool turned = false;
  uint8_t quarters = 0;  // clockwise from facing up (Spin is a full turn)
  for (uint8_t i = 0; i < r.count; ++i)
    if (r.steps[i] == LEFT || r.steps[i] == RIGHT) {
      turned = true;
      quarters += r.steps[i] == LEFT ? 3 : 1;
    }

  uint8_t met = OBJECTIVE_COMPLETION;
  switch (index_) {
    case 0:  // 2.1 Dance Party: 3+ cards run to the end; second: 3 cards, one swapped; bonus: 5 cards
      if (r.count < 3) return result(0, MSG_DANCE_MORE);
      if (r.count == 3) {
        if (!memory_) memory_ = (uint16_t)(r.steps[0] << 8 | r.steps[1] << 4 | r.steps[2]);
        else if (!sameDance(memory_, r.steps)) met |= OBJECTIVE_ANOTHER;
      }
      if (r.count >= kMaxSteps) met |= OBJECTIVE_BONUS;
      return result(met, met & OBJECTIVE_BONUS ? MSG_DANCE_BONUS : (met & OBJECTIVE_ANOTHER ? MSG_DANCE_SWAP : MSG_DANCE_WIN));

    case 1: {  // 2.2 Mix It Up: same cards, new order, and Oops used; second: 5 cards both times; bonus: 2 card sets
      if (r.count < 2) return result(0, MSG_MIX_MORE);
      bool reorder = false, newSet = true;
      for (uint8_t i = 0; i < dances_ && i < kKeep; ++i)
        if (sameCards(dance_[i], danceLen_[i], r.steps, r.count) && !sameSeq(dance_[i], danceLen_[i], r.steps, r.count))
          reorder = true;
      bool repeat = false;
      for (uint8_t i = 0; i < dances_ && i < kKeep; ++i)
        if (sameSeq(dance_[i], danceLen_[i], r.steps, r.count)) repeat = true;
      if (!repeat) {
        const uint8_t slot = dances_ < kKeep ? dances_++ : (uint8_t)(kKeep - 1);
        for (uint8_t i = 0; i < r.count; ++i) dance_[slot][i] = r.steps[i];
        danceLen_[slot] = r.count;
      }
      if (!reorder) return result(0, MSG_MIX_NOW);
      if (!oopsUsed_) return result(0, MSG_MIX_OOPS);
      for (uint8_t i = 0; i < reorders_; ++i)
        if (sameCards(reordered_[i], reorderedLen_[i], r.steps, r.count)) newSet = false;
      if (newSet && reorders_ < 2) {
        for (uint8_t i = 0; i < r.count; ++i) reordered_[reorders_][i] = r.steps[i];
        reorderedLen_[reorders_++] = r.count;
      }
      if (r.count == kMaxSteps) met |= OBJECTIVE_ANOTHER;  // the original has the same cards, so five too
      if (reorders_ >= 2) met |= OBJECTIVE_BONUS;
      return result(met, met & OBJECTIVE_BONUS ? MSG_MIX_BONUS : (met & OBJECTIVE_ANOTHER ? MSG_MIX_FIVE : MSG_MIX_WIN));
    }

    case 2: {  // 2.3 Find the Cake: end on the cake; second: one Happy, last; bonus: Happy first and last
      if (end != kCakeSquare) return result(0, MSG_CAKE_MISS);
      uint8_t happy = 0;
      for (uint8_t i = 0; i < r.count; ++i) happy += r.steps[i] == HAPPY;
      if (last == HAPPY && happy == 1) met |= OBJECTIVE_ANOTHER;
      if (last == HAPPY && r.steps[0] == HAPPY) met |= OBJECTIVE_BONUS;
      return result(met, met & OBJECTIVE_BONUS ? MSG_CAKE_BONUS : (met & OBJECTIVE_ANOTHER ? MSG_CAKE_HAPPY : MSG_CAKE_WIN));
    }

    case 3: {  // 2.4 Guess Where!: the answer decides (see answer())
      Verdict v;
      v.askGuess = true;
      v.msg = MSG_GUESS_ASK;
      lastSecret_ = (uint8_t)(r.secret % kSecrets);  // the program the robot really ran
      secret_ = (uint8_t)((r.secret + 1) % kSecrets);
      return v;
    }

    case 4: {  // 2.5 Catch the Star: end on the star with a turn; second: facing up; bonus: 2 routes
      if (end != kStarSquare) return result(0, MSG_STAR_MISS);
      if (!turned) return result(0, MSG_STAR_TURN);
      bool known = false;
      for (uint8_t i = 0; i < routes_; ++i)
        if (sameSeq(route_[i], routeLen_[i], r.path, r.pathLen)) known = true;
      if (!known && routes_ < 2) {
        for (uint8_t i = 0; i < r.pathLen; ++i) route_[routes_][i] = r.path[i];
        routeLen_[routes_++] = r.pathLen;
      }
      if (quarters % 4 == 0) met |= OBJECTIVE_ANOTHER;
      if (routes_ >= 2) met |= OBJECTIVE_BONUS;
      return result(met, met & OBJECTIVE_BONUS ? MSG_STAR_BONUS : (met & OBJECTIVE_ANOTHER ? MSG_STAR_UP : MSG_STAR_WIN));
    }

    case 5: {  // 2.6 Dodge the Rock: end on the target, never on the rock; second: celebrate there with
               // the fifth card; bonus: later, a different celebration
      for (uint8_t i = 0; i < r.pathLen; ++i)
        if (r.path[i] == kRockSquare) return result(0, MSG_ROCK_BUMP);
      if (end != kTargetSquare) return result(0, MSG_ROCK_MISS);
      if (r.count == kMaxSteps && (last == BEEP || last == HAPPY || last == SPIN)) {
        met |= OBJECTIVE_ANOTHER;
        if (!memory_) memory_ = last;
        else if (memory_ != last) met |= OBJECTIVE_BONUS;
      }
      return result(met, met & OBJECTIVE_BONUS ? MSG_ROCK_BONUS : (met & OBJECTIVE_ANOTHER ? MSG_ROCK_PARTY : MSG_ROCK_WIN));
    }
  }
  return result(0, MSG_NONE);
}

Verdict Session::answer(bool guessedRight) {
  if (index_ != 3 || lastSecret_ == 0xFF) return result(0, MSG_NONE);
  const uint8_t ran = lastSecret_;
  lastSecret_ = 0xFF;
  if (!guessedRight) return result(OBJECTIVE_COMPLETION, MSG_GUESS_NO);
  guessedMask_ |= (uint8_t)(1u << ran);
  const bool two = (guessedMask_ & (guessedMask_ - 1)) != 0;  // different programs, wherever they end
  return result((uint8_t)(OBJECTIVE_COMPLETION | OBJECTIVE_ANOTHER | (two ? OBJECTIVE_BONUS : 0)),
                two ? MSG_GUESS_BONUS : MSG_GUESS_YES);
}

} // namespace adv2
} // namespace mission
