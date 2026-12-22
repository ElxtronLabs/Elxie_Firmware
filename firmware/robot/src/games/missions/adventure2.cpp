#include "adventure2.h"

namespace adv2 {

static const MissionInfo kInfo[kMissions] = {
    {"2.1", "Dance Party", "dance: 3+ cards", true},
    {"2.2", "Mix It Up", "change the order", true},
    {"2.3", "Find the Cake", "cake: 3 ahead", true},
    {"2.4", "Guess Where!", "guess, then GO", false},
    {"2.5", "Catch the Star", "star: 2 up, 1 left", true},
    {"2.6", "Dodge the Rock", "target: 2 up,1 right", true},
};

const MissionInfo& info(uint8_t mission) { return kInfo[mission < kMissions ? mission : 0]; }

bool isStep(uint8_t code) { return code >= FORWARD && code <= HAPPY; }
bool allowed(uint8_t code) { return isStep(code) && code != BACK; }

const char* stepName(uint8_t code) {
  static const char* const kNames[] = {"Forward", "Back", "Turn left", "Turn right", "Spin",
                                       "Wait",    "Beep", "Lights",    "Happy"};
  return isStep(code) ? kNames[code - FORWARD] : "?";
}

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

void Session::begin(uint8_t mission) { *this = Session(); mission_ = mission < kMissions ? mission : 0; }

AddResult Session::add(uint8_t code) {
  if (!info(mission_).childProgram) return NOT_NOW;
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
  if (!info(mission_).childProgram) return secretProgram(secret_, out);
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

Verdict Session::result(bool win, bool bonus, const char* big, const char* small) {
  Verdict v;
  v.win = win;
  v.bonus = win && bonus;
  v.stars = !win ? 0 : (v.bonus ? 3 : 1);
  if (v.stars > best_) best_ = v.stars;
  v.big = big;
  v.small = small;
  return v;
}

Verdict Session::finish(const RunReport& r) {
  if (r.offMat) return result(false, false, "Oops!", "off the mat");
  if (!r.completed()) return result(false, false, "Stopped", "try again");
  const uint8_t end = r.pathLen ? r.finalSquare() : kStartSquare;
  bool turned = false;
  for (uint8_t i = 0; i < r.count; ++i)
    if (r.steps[i] == LEFT || r.steps[i] == RIGHT) turned = true;

  switch (mission_) {
    case 0:  // 2.1 Dance Party: 3+ cards run to the end; 5 cards = bonus
      if (r.count < 3) return result(false, false, "Nice!", "now use 3 cards");
      return result(true, r.count >= kMaxSteps, r.count >= kMaxSteps ? "Super dance!" : "Great dance!",
                    r.count >= kMaxSteps ? "5-card dance!" : "try 5 cards");

    case 1: {  // 2.2 Mix It Up: same cards, new order, and Oops used; bonus: 2 different dances mixed
      if (r.count < 2) return result(false, false, "Nice!", "use 2+ cards");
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
      if (!reorder) return result(false, false, "Now mix it!", "same cards, new order");
      if (!oopsUsed_) return result(false, false, "Mixed!", "now try Oops");
      for (uint8_t i = 0; i < reorders_; ++i)
        if (sameCards(reordered_[i], reorderedLen_[i], r.steps, r.count)) newSet = false;
      if (newSet && reorders_ < 2) {
        for (uint8_t i = 0; i < r.count; ++i) reordered_[reorders_][i] = r.steps[i];
        reorderedLen_[reorders_++] = r.count;
      }
      return result(true, reorders_ >= 2, reorders_ >= 2 ? "Two dances!" : "Order matters!",
                    reorders_ >= 2 ? "you mixed 2 dances" : "mix another dance");
    }

    case 2:  // 2.3 Find the Cake: end on the cake; bonus: Happy at the end
      if (end != kCakeSquare) return result(false, false, "Not the cake", "count the squares");
      return result(true, r.steps[r.count - 1] == HAPPY, "Yummy cake!",
                    r.steps[r.count - 1] == HAPPY ? "happy ending!" : "add Happy at the end");

    case 3: {  // 2.4 Guess Where!: the answer decides (see answer())
      Verdict v;
      v.askGuess = true;
      v.big = "Was it right?";
      v.small = "pat my head = yes";
      lastSecret_ = (uint8_t)(secret_ % kSecrets);
      secret_ = (uint8_t)((secret_ + 1) % kSecrets);
      return v;
    }

    case 4: {  // 2.5 Catch the Star: end on the star with a turn; bonus: a second, different route
      if (end != kStarSquare) return result(false, false, "No star", "try again");
      if (!turned) return result(false, false, "Use a turn", "try again");
      bool known = false;
      for (uint8_t i = 0; i < routes_; ++i)
        if (sameSeq(route_[i], routeLen_[i], r.steps, r.count)) known = true;
      if (!known && routes_ < 2) {
        for (uint8_t i = 0; i < r.count; ++i) route_[routes_][i] = r.steps[i];
        routeLen_[routes_++] = r.count;
      }
      return result(true, routes_ >= 2, routes_ >= 2 ? "Two routes!" : "Star caught!",
                    routes_ >= 2 ? "great planning" : "find another route");
    }

    case 5: {  // 2.6 Dodge the Rock: end on the target, never on the rock (app bonus: not here)
      for (uint8_t i = 0; i < r.pathLen; ++i)
        if (r.path[i] == kRockSquare) return result(false, false, "Bump! Rock!", "go around it");
      if (end != kTargetSquare) return result(false, false, "Not there", "find the target");
      return result(true, false, "Rock dodged!", "Adventure 2 done!");
    }
  }
  return result(false, false, "?", "");
}

Verdict Session::answer(bool guessedRight) {
  if (mission_ != 3 || lastSecret_ == 0xFF) return result(false, false, "", "");
  if (guessedRight) guessedMask_ |= (uint8_t)(1u << lastSecret_);
  lastSecret_ = 0xFF;
  uint8_t right = 0;
  for (uint8_t i = 0; i < kSecrets; ++i)
    if (guessedMask_ & (1u << i)) ++right;
  if (!guessedRight) return result(true, right >= 2, "Good try!", "watch it again: GO");
  return result(true, right >= 2, right >= 2 ? "Mind reader!" : "You got it!",
                right >= 2 ? "2 secrets guessed" : "guess the next: GO");
}

}  // namespace adv2
