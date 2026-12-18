#include <assert.h>

#include "../../src/core/MovementOwnerPolicy.h"

int main() {
  using Source = InputSource;
  assert(movementOwner(false, false) == Source::NONE);
  assert(movementOwner(true, false) == Source::BLE);
  assert(movementOwner(false, true) == Source::ESP_NOW);
  assert(movementOwner(true, true) == Source::ESP_NOW);

  assert(allowsMovement(Source::BLE, true, false));
  assert(!allowsMovement(Source::BLE, true, true));
  assert(allowsMovement(Source::ESP_NOW, true, true));
  assert(!allowsMovement(Source::ESP_NOW, true, false));
  assert(allowsNavigation(Source::BLE, true));
  assert(!allowsNavigation(Source::ESP_NOW, true));
  assert(allowsNavigation(Source::ESP_NOW, false));
  assert(!allowsNavigation(Source::NONE, false));
}
