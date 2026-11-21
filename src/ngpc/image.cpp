// SPDX-License-Identifier: MIT
#include "image.h"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace ngpc {

namespace {
uint32_t crc32(const uint8_t *p, size_t n, uint32_t crc = 0)
{
	static uint32_t table[256];
	static bool init = false;
	if (!init) {
		for (uint32_t i = 0; i < 256; ++i) {
			uint32_t c = i;
			for (int k = 0; k < 8; ++k)
				c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
			table[i] = c;
		}
		init = true;
	}
	crc = ~crc;
	for (size_t i = 0; i < n; ++i)
		crc = table[(crc ^ p[i]) & 0xff] ^ (crc >> 8);
	return ~crc;
}

void be32(std::vector<uint8_t> &v, uint32_t x)
{
	v.push_back(uint8_t(x >> 24));
	v.push_back(uint8_t(x >> 16));
	v.push_back(uint8_t(x >> 8));
	v.push_back(uint8_t(x));
}

void chunk(std::vector<uint8_t> &out, const char *type, const std::vector<uint8_t> &data)
{
	be32(out, uint32_t(data.size()));
	std::vector<uint8_t> body(type, type + 4);
	body.insert(body.end(), data.begin(), data.end());
	out.insert(out.end(), body.begin(), body.end());
	be32(out, crc32(body.data(), body.size()));
}

bool write_file(const std::string &path, const std::vector<uint8_t> &data)
{
	std::FILE *f = std::fopen(path.c_str(), "wb");
	if (!f)
		return false;
	const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
	return std::fclose(f) == 0 && ok;
}
} // namespace

bool write_png(const std::string &path, const uint32_t *pixels, int width, int height)
{
	std::vector<uint8_t> raw;
	raw.reserve(size_t(height) * (size_t(width) * 3 + 1));
	for (int y = 0; y < height; ++y) {
		raw.push_back(0);  // filter: none
		for (int x = 0; x < width; ++x) {
			const uint32_t p = pixels[size_t(y) * size_t(width) + size_t(x)];
			raw.push_back(uint8_t(p >> 16));
			raw.push_back(uint8_t(p >> 8));
			raw.push_back(uint8_t(p));
		}
	}
	// zlib stream made of stored (uncompressed) deflate blocks
	std::vector<uint8_t> z = { 0x78, 0x01 };
	size_t pos = 0;
	do {
		const size_t n = std::min<size_t>(65535, raw.size() - pos);
		const bool last = pos + n == raw.size();
		z.push_back(last ? 1 : 0);
		z.push_back(uint8_t(n));
		z.push_back(uint8_t(n >> 8));
		z.push_back(uint8_t(~n));
		z.push_back(uint8_t(~n >> 8));
		z.insert(z.end(), raw.begin() + long(pos), raw.begin() + long(pos + n));
		pos += n;
	} while (pos < raw.size());
	uint32_t a = 1, b = 0;
	for (uint8_t c : raw) {
		a = (a + c) % 65521;
		b = (b + a) % 65521;
	}
	be32(z, (b << 16) | a);

	std::vector<uint8_t> out = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
	std::vector<uint8_t> ihdr;
	be32(ihdr, uint32_t(width));
	be32(ihdr, uint32_t(height));
	ihdr.insert(ihdr.end(), { 8, 2, 0, 0, 0 });  // 8-bit RGB
	chunk(out, "IHDR", ihdr);
	chunk(out, "IDAT", z);
	chunk(out, "IEND", {});
	return write_file(path, out);
}

bool write_ppm(const std::string &path, const uint32_t *pixels, int width, int height)
{
	char hdr[64];
	const int n = std::snprintf(hdr, sizeof(hdr), "P6\n%d %d\n255\n", width, height);
	std::vector<uint8_t> out(hdr, hdr + n);
	for (int i = 0; i < width * height; ++i) {
		out.push_back(uint8_t(pixels[i] >> 16));
		out.push_back(uint8_t(pixels[i] >> 8));
		out.push_back(uint8_t(pixels[i]));
	}
	return write_file(path, out);
}

bool write_wav(const std::string &path, const int16_t *samples, size_t frames, int rate)
{
	std::vector<uint8_t> out;
	auto le32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) out.push_back(uint8_t(v >> (8 * i))); };
	auto le16 = [&](uint16_t v) { out.push_back(uint8_t(v)); out.push_back(uint8_t(v >> 8)); };
	const uint32_t bytes = uint32_t(frames * 4);
	out.insert(out.end(), { 'R', 'I', 'F', 'F' });
	le32(36 + bytes);
	out.insert(out.end(), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' });
	le32(16);
	le16(1);
	le16(2);
	le32(uint32_t(rate));
	le32(uint32_t(rate) * 4);
	le16(4);
	le16(16);
	out.insert(out.end(), { 'd', 'a', 't', 'a' });
	le32(bytes);
	for (size_t i = 0; i < frames * 2; ++i)
		le16(uint16_t(samples[i]));
	return write_file(path, out);
}

} // namespace ngpc
