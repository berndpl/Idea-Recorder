// What differs between the two images. variant_dev.cpp and variant_release.cpp are the only files, together with the
// console, that are built for one of them alone (S1-09); names and numbers follow platform::developmentBuild().
#pragma once
#include "app/app.h"

namespace variant {
void begin();
[[noreturn]] void start(platform::Board& board);     // the application, or the self-test
}  // namespace variant
