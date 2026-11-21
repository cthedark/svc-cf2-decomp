// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

namespace ngpc {

// Fills 256 characters x 8 rows of 1-bpp pixels (bit 7 = leftmost).
void build_system_font(uint8_t out[256 * 8]);

} // namespace ngpc
