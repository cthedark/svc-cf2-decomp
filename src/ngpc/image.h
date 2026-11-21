// SPDX-License-Identifier: MIT
// Minimal image writers (no dependencies): PNG with stored deflate blocks, and PPM.
#pragma once

#include <cstdint>
#include <string>

namespace ngpc {

// pixels: width*height of 0x00RRGGBB.
bool write_png(const std::string &path, const uint32_t *pixels, int width, int height);
bool write_ppm(const std::string &path, const uint32_t *pixels, int width, int height);

// Interleaved stereo 16-bit PCM.
bool write_wav(const std::string &path, const int16_t *samples, size_t frames, int rate);

} // namespace ngpc
