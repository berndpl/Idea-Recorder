#pragma once

#include "sdmmc_cmd.h"

namespace w154 {
// Used only on the isolated Disk Mode boot, before the Recorder opens a library.
sdmmc_card_t* openDiskCard();
}
