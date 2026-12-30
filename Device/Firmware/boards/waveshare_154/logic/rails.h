// Power-up and power-down order of the board (HARDWARE-FACTS 5 and 19). The battery hold is not here: see hold.h.
#pragma once
#include "boards/waveshare_154/bus.h"

namespace w154 {

void powerUp(Bus& bus);

// The last step before deep sleep. The codec must be stopped first, because it needs I2C and its clock.
// The panel loses its power too. Keeping it would allow a partial first refresh (17.2), but the sleep picture is a
// full-screen drawing and must be followed by a full refresh anyway, and three more pins would have to be held.
void powerDown(Bus& bus);

// The button that ends the sleep is up, checked twice: a pressed one would wake the board at once, in a loop (6).
bool wakeButtonReleased(Bus& bus);
// Waits for that. false: still pressed after 30 s, so it is stuck, perhaps in a bag. Then the board must sleep without it.
bool waitForRelease(Bus& bus);

}  // namespace w154
