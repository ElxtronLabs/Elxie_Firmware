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
    {"2.6", "Dodge the Rock", "target: 2 up,1 right", true},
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
    {"Nice!", "now use 3 cards"}, {"Great dance!", "try 5 cards"}, {"Super dance!", "5-card dance!"},
    {"Nice!", "use 2+ cards"}, {"Now mix it!", "same cards, new order"}, {"Mixed!", "now try Oops"},
    {"Order matters!", "mix another dance"}, {"Two dances!", "you mixed 2 dances"},
    {"Not the cake", "count the squares"}, {"Yummy cake!", "add Happy at the end"}, {"Yummy cake!", "happy ending!"},
    {"Was it right?", "pat my head = yes"}, {"Good try!", "watch it again: GO"}, {"You got it!", "guess the next: GO"},
    {"Mind reader!", "2 secrets guessed"},
    {"No star", "try again"}, {"Use a turn", "try again"}, {"Star caught!", "find another route"},
    {"Two routes!", "great planning"},
    {"Bump! Rock!", "go around it"}, {"Not there", "find the target"}, {"Rock dodged!", "Adventure 2 done!"},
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

void Session::begin(uint8_t index) { *this = Session(); index_ = index < kMissions ? index : 0; }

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

Verdict Session::result(bool win, bool bonus, uint8_t msg) {
  Verdict v;
  v.win = win;
  v.bonus = win && bonus;
  v.stars = !win ? 0 : (v.bonus ? 3 : 1);
  if (v.stars > best_) best_ = v.stars;
  v.msg = msg;
  return v;
}

Verdict Session::finish(const CardRun& r) {
  if (r.offMat) return result(false, false, MSG_OFF_MAT);
  if (!r.completed()) return result(false, false, MSG_STOPPED);
  const uint8_t end = r.pathLen ? r.finalSquare() : kStartSquare;
  bool turned = false;
  for (uint8_t i = 0; i < r.count; ++i)
    if (r.steps[i] == LEFT || r.steps[i] == RIGHT) turned = true;

  switch (index_) {
    case 0:  // 2.1 Dance Party: 3+ cards run to the end; 5 cards = bonus
      if (r.count < 3) return result(false, false, MSG_DANCE_MORE);
      return result(true, r.count >= kMaxSteps, r.count >= kMaxSteps ? MSG_DANCE_BONUS : MSG_DANCE_WIN);

    case 1: {  // 2.2 Mix It Up: same cards, new order, and Oops used; bonus: 2 different dances mixed
      if (r.count < 2) return result(false, false, MSG_MIX_MORE);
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
      if (!reorder) return result(false, false, MSG_MIX_NOW);
      if (!oopsUsed_) return result(false, false, MSG_MIX_OOPS);
      for (uint8_t i = 0; i < reorders_; ++i)
        if (sameCards(reordered_[i], reorderedLen_[i], r.steps, r.count)) newSet = false;
      if (newSet && reorders_ < 2) {
        for (uint8_t i = 0; i < r.count; ++i) reordered_[reorders_][i] = r.steps[i];
        reorderedLen_[reorders_++] = r.count;
      }
      return result(true, reorders_ >= 2, reorders_ >= 2 ? MSG_MIX_BONUS : MSG_MIX_WIN);
    }

    case 2:  // 2.3 Find the Cake: end on the cake; bonus: Happy at the end
      if (end != kCakeSquare) return result(false, false, MSG_CAKE_MISS);
      return result(true, r.steps[r.count - 1] == HAPPY, r.steps[r.count - 1] == HAPPY ? MSG_CAKE_BONUS : MSG_CAKE_WIN);

    case 3: {  // 2.4 Guess Where!: the answer decides (see answer())
      Verdict v;
      v.askGuess = true;
      v.msg = MSG_GUESS_ASK;
      lastSecret_ = (uint8_t)(r.secret % kSecrets);  // the program the robot really ran
      secret_ = (uint8_t)((r.secret + 1) % kSecrets);
      return v;
    }

    case 4: {  // 2.5 Catch the Star: end on the star with a turn; bonus: a second, different route
      if (end != kStarSquare) return result(false, false, MSG_STAR_MISS);
      if (!turned) return result(false, false, MSG_STAR_TURN);
      bool known = false;
      for (uint8_t i = 0; i < routes_; ++i)
        if (sameSeq(route_[i], routeLen_[i], r.steps, r.count)) known = true;
      if (!known && routes_ < 2) {
        for (uint8_t i = 0; i < r.count; ++i) route_[routes_][i] = r.steps[i];
        routeLen_[routes_++] = r.count;
      }
      return result(true, routes_ >= 2, routes_ >= 2 ? MSG_STAR_BONUS : MSG_STAR_WIN);
    }

    case 5: {  // 2.6 Dodge the Rock: end on the target, never on the rock (app bonus: not here)
      for (uint8_t i = 0; i < r.pathLen; ++i)
        if (r.path[i] == kRockSquare) return result(false, false, MSG_ROCK_BUMP);
      if (end != kTargetSquare) return result(false, false, MSG_ROCK_MISS);
      return result(true, false, MSG_ROCK_WIN);
    }
  }
  return result(false, false, MSG_NONE);
}

Verdict Session::answer(bool guessedRight) {
  if (index_ != 3 || lastSecret_ == 0xFF) return result(false, false, MSG_NONE);
  if (guessedRight) guessedMask_ |= (uint8_t)(1u << lastSecret_);
  lastSecret_ = 0xFF;
  uint8_t right = 0;
  for (uint8_t i = 0; i < kSecrets; ++i)
    if (guessedMask_ & (1u << i)) ++right;
  if (!guessedRight) return result(true, right >= 2, right >= 2 ? MSG_GUESS_BONUS : MSG_GUESS_NO);
  return result(true, right >= 2, right >= 2 ? MSG_GUESS_BONUS : MSG_GUESS_YES);
}

} // namespace adv2
} // namespace mission
