// SPDX-License-Identifier: MIT
// PNG art for hi-res packs, decoded by stb_image (third_party/stb_image, public domain /
// MIT). See parse_png in art.h for which PNG forms are accepted.
#include "art.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_MAX_DIMENSIONS (1 << 15)
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif
#include "stb_image.h"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <climits>

namespace cf2::hires {

bool is_png(const std::vector<uint8_t> &b)
{
	static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
	return b.size() >= 8 && std::equal(sig, sig + 8, b.begin());
}

bool parse_png(const std::vector<uint8_t> &b, Image &out, std::string *err)
{
	// IHDR is the first chunk: signature, length, "IHDR", width, height, depth, colour type.
	if (!is_png(b) || b.size() < 33 || b[12] != 'I' || b[13] != 'H' || b[14] != 'D' || b[15] != 'R') {
		*err = "not a PNG file";
		return false;
	}
	if (b.size() > size_t(INT_MAX)) {
		*err = "PNG file too large";
		return false;
	}
	const int depth = b[24], type = b[25];
	int channels;
	switch (type) {
	case 0: case 4: channels = 1; break;  // grey (+ alpha, ignored): colour indices
	case 2: case 6: channels = 3; break;  // RGB (+ alpha, ignored): detail art
	case 3:
		*err = "palette PNG: save indexed art as greyscale (values 0-3), detail as RGB";
		return false;
	default:
		*err = "unknown PNG colour type " + std::to_string(type);
		return false;
	}
	int w = 0, h = 0, n = 0;
	stbi_uc *px = stbi_load_from_memory(b.data(), int(b.size()), &w, &h, &n, channels);
	if (!px) {
		*err = std::string("bad PNG: ") + stbi_failure_reason();
		return false;
	}
	out.w = w;
	out.h = h;
	out.channels = channels;
	out.px.assign(px, px + size_t(w) * size_t(h) * size_t(channels));
	stbi_image_free(px);
	// stb_image scales 1/2/4-bit grey to 0-255; indexed art wants the stored values.
	if (channels == 1 && depth < 8) {
		const int step = 255 / ((1 << depth) - 1);
		for (uint8_t &v : out.px)
			v = uint8_t(v / step);
	}
	return true;
}

} // namespace cf2::hires
