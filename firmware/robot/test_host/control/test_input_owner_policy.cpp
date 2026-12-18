#include <assert.h>

#include "../../src/core/InputOwnerPolicy.h"

int main() {
  using Source = InputSource;
  assert(connectedInputOwner(Source::NONE, false, false) == Source::NONE);
  assert(connectedInputOwner(Source::NONE, true, false) == Source::BLE);
  assert(connectedInputOwner(Source::NONE, false, true) == Source::ESP_NOW);
  assert(connectedInputOwner(Source::NONE, true, true) == Source::BLE);

  // A second link does not preempt the peer already controlling the robot.
  assert(connectedInputOwner(Source::ESP_NOW, true, true) == Source::ESP_NOW);
  assert(connectedInputOwner(Source::BLE, true, true) == Source::BLE);

  // If the active peer disconnects, the remaining peer becomes the new owner.
  assert(connectedInputOwner(Source::ESP_NOW, true, false) == Source::BLE);
  assert(connectedInputOwner(Source::BLE, false, true) == Source::ESP_NOW);
  assert(connectedInputOwner(Source::BLE, false, false) == Source::NONE);
  assert(connectedInputOwner(Source::ESP_NOW, false, false) == Source::NONE);
}
