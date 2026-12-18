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

  assert(isWithinFreshnessWindow(100, 299, 200));
  assert(!isWithinFreshnessWindow(100, 300, 200));
  assert(isWithinFreshnessWindow(UINT32_MAX - 4, 4, 10));
  assert(!isWithinFreshnessWindow(UINT32_MAX - 4, 5, 10));
  assert(allowsFreshMovement(Source::ESP_NOW, true, true, 100, 299, 200));
  assert(!allowsFreshMovement(Source::BLE, true, true, 100, 200, 300));
  assert(!allowsFreshMovement(Source::ESP_NOW, true, true, 100, 300, 200));
  assert(allowsFreshNavigation(Source::BLE, true, 100, 399, 300));
  assert(!allowsFreshNavigation(Source::BLE, true, 100, 400, 300));
  assert(!allowsFreshNavigation(Source::ESP_NOW, true, 100, 200, 200));

  RemoteTakeover takeover;
  takeover.onSourceChanged(Source::ESP_NOW, true);
  assert(!takeover.accepts(Source::ESP_NOW, false));
  assert(!takeover.accepts(Source::ESP_NOW, true));
  assert(takeover.accepts(Source::ESP_NOW, false));
  takeover.onSourceChanged(Source::ESP_NOW, true);
  takeover.onSourceChanged(Source::BLE, false);
  assert(takeover.accepts(Source::BLE, false));
  takeover.onSourceChanged(Source::ESP_NOW, false);
  assert(takeover.accepts(Source::ESP_NOW, false));
}
