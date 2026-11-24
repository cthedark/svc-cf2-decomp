// SPDX-License-Identifier: MIT
#include "pack.h"

#include "game/l10n_json.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace cf2::gfx {

namespace fs = std::filesystem;
using cf2::game::l10n::Json;

uint64_t tile_key(const uint8_t *tile16)
{
	uint64_t h = 0xcbf29ce484222325ull;
	for (int i = 0; i < 16; ++i) {
		h ^= tile16[i];
		h *= 0x100000001b3ull;
	}
	return h;
}

namespace {

int hex_digit(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

bool parse_hex(const std::string &s, size_t digits, uint8_t *out)
{
	if (s.size() != digits)
		return false;
	for (size_t i = 0; i < digits; i += 2) {
		const int hi = hex_digit(s[i]), lo = hex_digit(s[i + 1]);
		if (hi < 0 || lo < 0)
			return false;
		out[i / 2] = uint8_t(hi << 4 | lo);
	}
	return true;
}

bool parse_key(const std::string &s, uint64_t *key)
{
	uint8_t b[8];
	if (!parse_hex(s, 16, b))
		return false;
	uint64_t k = 0;
	for (uint8_t x : b)
		k = k << 8 | x;
	*key = k;
	return true;
}

} // namespace

bool Pack::load(const std::string &path, std::string *err)
{
	fs::path p(path);
	if (fs::is_directory(p))
		p /= "pack.json";
	std::ifstream f(p, std::ios::binary);
	if (!f) {
		*err = "cannot open " + p.string();
		return false;
	}
	std::stringstream ss;
	ss << f.rdbuf();
	if (!parse(ss.str(), p.parent_path().string(), err)) {
		*err = p.string() + ": " + *err;
		return false;
	}
	return true;
}

bool Pack::parse(const std::string &text, const std::string &dir, std::string *err)
{
	Json doc;
	if (!cf2::game::l10n::parse_json(text, doc, err))
		return false;
	if (doc.type != Json::Object || doc.get_string("format") != "cf2-gfx/1") {
		*err = "not a cf2-gfx/1 pack (\"format\" must be \"cf2-gfx/1\")";
		return false;
	}
	m_name = doc.get_string("name");
	const Json *items = doc.get("items");
	if (!items || items->type != Json::Array) {
		*err = "\"items\" must be an array";
		return false;
	}
	m_items.clear();
	for (const Json &it : items->array) {
		PackItem item;
		item.id = it.get_string("id");
		if (item.id.empty()) {
			*err = "an item has no \"id\"";
			return false;
		}
		const Json *tiles = it.get("tiles");
		if (!tiles || tiles->type != Json::Array || tiles->array.empty()) {
			*err = item.id + ": \"tiles\" must be a non-empty array";
			return false;
		}
		std::set<uint64_t> keys;
		for (const Json &t : tiles->array) {
			PackTile pt;
			if (!parse_key(t.get_string("key"), &pt.key)) {
				*err = item.id + ": a tile \"key\" must be 16 hex digits";
				return false;
			}
			if (!parse_hex(t.get_string("data"), 32, pt.data.data())) {
				*err = item.id + ": a tile \"data\" must be 32 hex digits (16 bytes, 2bpp)";
				return false;
			}
			if (!keys.insert(pt.key).second) {
				*err = item.id + ": key " + t.get_string("key") + " is listed twice";
				return false;
			}
			if (const Json *solo = t.get("solo"); solo && solo->type == Json::Bool)
				pt.solo = solo->boolean;
			if (const Json *cells = t.get("cells")) {
				if (cells->type != Json::Array || cells->array.empty()) {
					*err = item.id + ": \"cells\" must be a non-empty array of [plane, cell]";
					return false;
				}
				for (const Json &c : cells->array) {
					const bool ok = c.type == Json::Array && c.array.size() == 2 &&
					                c.array[0].type == Json::Number && c.array[1].type == Json::Number;
					const long plane = ok ? std::lround(c.array[0].number) : 0;
					const long cell = ok ? std::lround(c.array[1].number) : -1;
					if (!ok || (plane != 1 && plane != 2) || cell < 0 || cell > 1023) {
						*err = item.id + ": a cell must be [plane 1 or 2, cell 0-1023]";
						return false;
					}
					pt.cells.push_back(uint16_t((plane - 1) << 10 | cell));
				}
			}
			item.tiles.push_back(pt);
		}
		if (const Json *req = it.get("require"); req && req->type == Json::Array)
			for (const Json &k : req->array) {
				uint64_t key = 0;
				if (k.type != Json::String || !parse_key(k.string, &key)) {
					*err = item.id + ": a \"require\" key must be 16 hex digits";
					return false;
				}
				if (!keys.insert(key).second) {
					*err = item.id + ": key " + k.string + " is listed twice";
					return false;
				}
				item.require.push_back(key);
			}
		const int n = int(keys.size());
		item.min_tiles = n;
		if (const Json *m = it.get("min_tiles"); m && m->type == Json::Number) {
			item.min_tiles = int(std::lround(m->number));
			if (item.min_tiles < 1 || item.min_tiles > n) {
				*err = item.id + ": \"min_tiles\" must be 1.." + std::to_string(n);
				return false;
			}
		}
		if (const Json *h = it.get("hires"); h && h->type == Json::Object) {
			const Json *s = h->get("scale");
			item.hires_scale = s && s->type == Json::Number ? int(std::lround(s->number)) : 0;
			const std::string img = h->get_string("image");
			if (item.hires_scale < 2 || img.empty()) {
				*err = item.id + ": \"hires\" needs \"scale\" >= 2 and \"image\"";
				return false;
			}
			item.hires_image = (fs::path(dir) / img).string();
		}
		m_items.push_back(std::move(item));
	}
	return true;
}

bool load_language_graphics(const std::string &lang_path, Pack &out, bool *found, std::string *err)
{
	*found = false;
	std::ifstream f(lang_path, std::ios::binary);
	if (!f) {
		*err = "cannot open " + lang_path;
		return false;
	}
	std::stringstream ss;
	ss << f.rdbuf();
	Json doc;
	if (!cf2::game::l10n::parse_json(ss.str(), doc, err)) {
		*err = lang_path + ": " + *err;
		return false;
	}
	const Json *g = doc.get("graphics");
	if (!g)
		return true;
	std::vector<std::string> paths;
	if (g->type == Json::String)
		paths.push_back(g->string);
	else if (g->type == Json::Array)
		for (const Json &p : g->array)
			if (p.type == Json::String)
				paths.push_back(p.string);
	if (paths.empty()) {
		*err = lang_path + ": \"graphics\" must be a path or an array of paths";
		return false;
	}
	const fs::path base = fs::path(lang_path).parent_path();
	for (const std::string &p : paths) {
		Pack pack;
		if (!pack.load((base / p).string(), err))
			return false;
		out.merge(pack);
	}
	*found = true;
	return true;
}

void Pack::merge(const Pack &other)
{
	if (m_name.empty())
		m_name = other.m_name;
	m_items.insert(m_items.end(), other.m_items.begin(), other.m_items.end());
}

} // namespace cf2::gfx
