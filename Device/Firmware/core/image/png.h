// A screenshot as a PNG file: one bit per pixel, not compressed, so it needs neither tables nor working memory.
#pragma once
#include <string>

#include "core/gfx/canvas.h"

namespace image {

std::string png(const gfx::Canvas& canvas);

}  // namespace image
