// SPDX-License-Identifier: MIT
// The layout table (layout.h). The ROM values: the prompt records at
// 0x2061B2-0x2061E1 and 0x206356-0x206379; the card list's map commands at
// 0x251F1A-0x251F43 (docs/notes-game.md, wave 5).
#include "layout.h"

#include <cmath>
#include <fstream>
#include <sstream>

namespace cf2::game::layout {

namespace {

constexpr int kScreenCols = 20;
constexpr int kCountTiles = 5, kAlbumNumberTiles = 4, kAlbumCountTiles = 2;
// Card names are drawn into 8 tiles per row at 0x160 + 8 * row, followed by
// the count cells at 0x1A0: more would need the cells moved (not done yet).
constexpr int kMaxNameTiles = 8;

const Table *g_active = nullptr;

} // namespace

const std::vector<Field> &fields()
{
	static const std::vector<Field> f = {
		{ YES_X, "prompt.yes_no.yes_x", 5, 1, 17, "yes/no prompt: column of \"yes\" (the cursor is one column left)" },
		{ NO_X, "prompt.yes_no.no_x", 10, 1, 17, "yes/no prompt: column of \"no\"" },
		{ ALT_YES_X, "prompt.yes_no_alt.yes_x", 2, 1, 17, "second yes/no layout: column of \"yes\"" },
		{ ALT_NO_X, "prompt.yes_no_alt.no_x", 7, 1, 17, "second yes/no layout: column of \"no\"" },
		{ CHOICE_X, "prompt.choice.x", 2, 1, 17, "2/3-choice lists: column of the choices" },
		// (the cursor bar and the label under the list are drawn by ROM code at fixed
		// rows, so the list cannot move up or down yet: the range is the ROM's row)
		{ LIST_TOP, "card_list.top", 3, 3, 3, "card list: map row of the first of 8 rows (fixed for now)" },
		{ LIST_KIND_X, "card_list.kind.x", 2, 0, kScreenCols - 1, "card list: column of the ability kind icon" },
		{ LIST_NAME_X, "card_list.name.x", 3, 0, kScreenCols - 1, "card list: column of the card name" },
		{ LIST_NAME_TILES, "card_list.name.tiles", 8, 1, kMaxNameTiles, "card list: tiles for the card name" },
		{ LIST_COUNT_X, "card_list.count.x", 13, 0, kScreenCols - kCountTiles, "card list: column of \"in deck/owned\" (5 tiles)" },
		{ ALBUM_NUMBER_X, "card_album.number.x", 2, 0, kScreenCols - kAlbumNumberTiles, "card album: column of the card number (4 tiles)" },
		{ ALBUM_KIND_X, "card_album.kind.x", 7, 0, kScreenCols - 1, "card album: column of the ability kind icon" },
		{ ALBUM_NAME_X, "card_album.name.x", 8, 0, kScreenCols - 1, "card album: column of the card name" },
		{ ALBUM_NAME_TILES, "card_album.name.tiles", 8, 1, kMaxNameTiles, "card album: tiles for the card name" },
		{ ALBUM_COUNT_X, "card_album.count.x", 17, 0, kScreenCols - kAlbumCountTiles, "card album: column of the copies owned (2 tiles)" },
	};
	return f;
}

const Field *find(const std::string &key)
{
	for (const Field &f : fields())
		if (key == f.key)
			return &f;
	return nullptr;
}

Table::Table() { reset(); }

void Table::reset()
{
	for (const Field &f : fields())
		m_v[f.id] = f.rom;
}

bool Table::changed(Id id) const { return m_v[id] != fields()[id].rom; }

bool Table::any_changed() const
{
	for (const Field &f : fields())
		if (changed(f.id))
			return true;
	return false;
}

bool Table::set(const std::string &key, int value, std::string *err)
{
	const Field *f = find(key);
	if (!f) {
		if (err)
			*err = "layout: unknown field '" + key + "'";
		return false;
	}
	if (value < f->min || value > f->max) {
		if (err)
			*err = "layout: " + key + " = " + std::to_string(value) + " is outside " + std::to_string(f->min) + "-" +
			       std::to_string(f->max);
		return false;
	}
	m_v[f->id] = value;
	return true;
}

bool Table::load(const l10n::Json &obj, std::string *err)
{
	if (obj.type != l10n::Json::Object) {
		if (err)
			*err = "layout: must be an object of field names and integers";
		return false;
	}
	Table t = *this;
	for (const auto &[key, v] : obj.object) {
		if (v.type != l10n::Json::Number || v.number != std::floor(v.number)) {
			if (err)
				*err = "layout: " + key + " must be an integer";
			return false;
		}
		if (!t.set(key, int(v.number), err))
			return false;
	}
	if (!t.check(err))
		return false;
	*this = t;
	return true;
}

bool Table::check(std::string *err) const
{
	auto fail = [&](const std::string &m) {
		if (err)
			*err = "layout: " + m;
		return false;
	};
	if (get(YES_X) >= get(NO_X))
		return fail("prompt.yes_no.yes_x must be left of prompt.yes_no.no_x (the cursor moves left/right)");
	if (get(ALT_YES_X) >= get(ALT_NO_X))
		return fail("prompt.yes_no_alt.yes_x must be left of prompt.yes_no_alt.no_x");
	const int name0 = get(LIST_NAME_X), name1 = name0 + get(LIST_NAME_TILES);
	const int count0 = get(LIST_COUNT_X), count1 = count0 + kCountTiles;
	if (name1 > kScreenCols)
		return fail("card_list.name.x + card_list.name.tiles runs off the screen (20 columns)");
	if (name0 < count1 && count0 < name1)
		return fail("card_list: the name and the count overlap (both on scroll plane 2)");
	// the album's number, name and count cells are all on plane 2
	struct Span {
		int x0, x1;
		const char *what;
	};
	const Span album[] = {
		{ get(ALBUM_NUMBER_X), get(ALBUM_NUMBER_X) + kAlbumNumberTiles, "card_album.number" },
		{ get(ALBUM_NAME_X), get(ALBUM_NAME_X) + get(ALBUM_NAME_TILES), "card_album.name" },
		{ get(ALBUM_COUNT_X), get(ALBUM_COUNT_X) + kAlbumCountTiles, "card_album.count" },
	};
	if (album[1].x1 > kScreenCols)
		return fail("card_album.name.x + card_album.name.tiles runs off the screen (20 columns)");
	for (int i = 0; i < 3; ++i)
		for (int j = i + 1; j < 3; ++j)
			if (album[i].x0 < album[j].x1 && album[j].x0 < album[i].x1)
				return fail(std::string(album[i].what) + " and " + album[j].what + " overlap (both on scroll plane 2)");
	return true;
}

bool load_file(const std::string &path, Table &t, std::string *err)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) {
		if (err)
			*err = "layout: cannot read " + path;
		return false;
	}
	std::stringstream ss;
	ss << f.rdbuf();
	l10n::Json doc;
	if (!l10n::parse_json(ss.str(), doc, err))
		return false;
	const l10n::Json *obj = doc.get("layout");
	if (!obj && doc.get("strings"))
		return true;  // a language file that keeps the ROM's layout
	return t.load(obj ? *obj : doc, err);
}

const Table *active() { return g_active; }
void set_active(const Table *table) { g_active = table; }

int get(Id id) { return g_active ? g_active->get(id) : fields()[id].rom; }

} // namespace cf2::game::layout
