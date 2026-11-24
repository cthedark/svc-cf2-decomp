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
// Card names: up to 16 tiles per row at 0x160 + n * row; more than 8 moves the
// count cells to other tiles (screens.h, wave 6 cards worker).
constexpr int kMaxNameTiles = 16;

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
		{ MENU_AUTO, "menu.auto", 0, 0, 1, "1 = lay out every translated menu automatically (menu.h auto_layout)" },
	};
	// (cards worker, wave 6) fields other files register follow, ids from COUNT
	static const std::vector<Field> all = [] {
		std::vector<Field> v = f;
		v.insert(v.end(), card_fields().begin(), card_fields().end());
		return v;
	}();
	return all;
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
	m_menus.clear();
}

const menu::Override *Table::menu(int id) const
{
	const auto it = m_menus.find(id);
	return it == m_menus.end() ? nullptr : &it->second;
}

bool Table::read_menu(const std::string &key, const l10n::Json &v, int &id, menu::Override &out, std::string *err)
{
	auto fail = [&](const std::string &m) {
		if (err)
			*err = "layout: " + key + ": " + m;
		return false;
	};
	const std::string digits = key.substr(5);
	if (digits.empty() || digits.size() > 4 || digits.find_first_not_of("0123456789") != std::string::npos)
		return fail("a menu key is menu.<text id>");
	id = std::stoi(digits);
	if (id > kMenuIdMax)
		return fail("text id must be 0-" + std::to_string(kMenuIdMax));
	out = menu::Override();
	if (v.type == l10n::Json::String) {
		if (v.string != "auto")
			return fail("must be \"auto\" or an object");
		out.automatic = true;
		return true;
	}
	if (v.type != l10n::Json::Object)
		return fail("must be \"auto\" or an object");
	for (const auto &[name, m] : v.object) {
		if (name == "auto") {
			if (m.type != l10n::Json::Bool)
				return fail("\"auto\" must be true or false");
			out.automatic = m.boolean;
		} else if (name == "links") {
			if (m.type != l10n::Json::String || (m.string != "auto" && m.string != "record"))
				return fail("\"links\" must be \"auto\" or \"record\"");
			out.links_auto = m.string == "auto";
		} else if (name == "items") {
			if (m.type != l10n::Json::Array || m.array.size() > 255)
				return fail("\"items\" must be a list of item objects");
			for (const l10n::Json &item : m.array) {
				if (item.type != l10n::Json::Object)
					return fail("every item must be an object");
				menu::ItemOverride io;
				struct F {
					const char *name;
					int *dst, min, max;
				};
				const F fs[] = {
					{ "x", &io.x, 0, menu::kWindowCols - 1 },  { "y", &io.y, 0, menu::kRows - 1 },
					{ "width", &io.width, 0, menu::kWindowCols }, { "up", &io.up, 0, kMenuLinkMax },
					{ "down", &io.down, 0, kMenuLinkMax },      { "left", &io.left, 0, kMenuLinkMax },
					{ "right", &io.right, 0, kMenuLinkMax },
				};
				for (const auto &[iname, iv] : item.object) {
					const F *f = nullptr;
					for (const F &c : fs)
						if (iname == c.name)
							f = &c;
					if (!f)
						return fail("unknown item field '" + iname + "'");
					if (iv.type != l10n::Json::Number || iv.number != std::floor(iv.number) || iv.number < f->min ||
					    iv.number > f->max)
						return fail(std::string("item ") + f->name + " must be an integer " + std::to_string(f->min) + "-" +
						            std::to_string(f->max));
					*f->dst = int(iv.number);
				}
				out.items.push_back(io);
			}
		} else {
			return fail("unknown member '" + name + "' (auto, links, items)");
		}
	}
	return true;
}

bool Table::changed(Id id) const { return m_v[id] != fields()[id].rom; }

bool Table::any_changed() const
{
	if (!m_menus.empty())
		return true;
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
		if (key.rfind("menu.", 0) == 0 && key != "menu.auto") {
			int id = 0;
			menu::Override o;
			if (!read_menu(key, v, id, o, err))
				return false;
			t.m_menus[id] = o;
			continue;
		}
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

const std::vector<Constraint> &constraints()
{
	static const std::vector<Constraint> c = {
		{ Constraint::Less, { { "prompt.yes_no.yes_x", nullptr, 0 }, { "prompt.yes_no.no_x", nullptr, 0 } }, 0,
		  "prompt.yes_no.yes_x must be left of prompt.yes_no.no_x (the cursor moves left/right)" },
		{ Constraint::Less, { { "prompt.yes_no_alt.yes_x", nullptr, 0 }, { "prompt.yes_no_alt.no_x", nullptr, 0 } }, 0,
		  "prompt.yes_no_alt.yes_x must be left of prompt.yes_no_alt.no_x" },
		{ Constraint::Within, { { "card_list.name.x", "card_list.name.tiles", 0 } }, kScreenCols,
		  "card_list.name.x + card_list.name.tiles runs off the screen (20 columns)" },
		{ Constraint::Disjoint, { { "card_list.name.x", "card_list.name.tiles", 0 }, { "card_list.count.x", nullptr, kCountTiles } }, 0,
		  "card_list: the name and the count overlap (both on scroll plane 2)" },
		{ Constraint::Within, { { "card_album.name.x", "card_album.name.tiles", 0 } }, kScreenCols,
		  "card_album.name.x + card_album.name.tiles runs off the screen (20 columns)" },
		{ Constraint::Disjoint,
		  { { "card_album.number.x", nullptr, kAlbumNumberTiles },
		    { "card_album.name.x", "card_album.name.tiles", 0 },
		    { "card_album.count.x", nullptr, kAlbumCountTiles } },
		  0, "card_album: the number, the name and the count must not overlap (all on scroll plane 2)" },
		// (wave 7) the card shop / trade machine list: one of the two counts shows
		{ Constraint::Within, { { "card_shop.name.x", "card_shop.name.tiles", 0 } }, kScreenCols,
		  "card_shop.name.x + card_shop.name.tiles runs off the screen (20 columns)" },
		{ Constraint::Disjoint, { { "card_shop.name.x", "card_shop.name.tiles", 0 }, { "card_shop.count.x", nullptr, kCountTiles } }, 0,
		  "card_shop: the name and the count overlap (both on scroll plane 2)" },
		{ Constraint::Disjoint, { { "card_shop.name.x", "card_shop.name.tiles", 0 }, { "card_shop.copies.x", nullptr, kAlbumCountTiles } }, 0,
		  "card_shop: the name and the trade machine's copies count overlap (both on scroll plane 2)" },
		// (wave 8) the card lists' cursor arrow (a sprite, every list) beside each list's cells
		// (pairwise: a name and a kind icon may share columns, they are on different planes)
		{ Constraint::Disjoint, { { "card_list.cursor.x", nullptr, 1 }, { "card_list.name.x", "card_list.name.tiles", 0 } }, 0,
		  "card_list: the cursor arrow must not stand on the name" },
		{ Constraint::Disjoint, { { "card_list.cursor.x", nullptr, 1 }, { "card_list.kind.x", nullptr, 1 } }, 0,
		  "card_list: the cursor arrow must not stand on the kind icon" },
		{ Constraint::Disjoint, { { "card_list.cursor.x", nullptr, 1 }, { "card_shop.name.x", "card_shop.name.tiles", 0 } }, 0,
		  "card_shop: the cursor arrow (card_list.cursor.x) must not stand on the name" },
		{ Constraint::Disjoint, { { "card_list.cursor.x", nullptr, 1 }, { "card_shop.kind.x", nullptr, 1 } }, 0,
		  "card_shop: the cursor arrow (card_list.cursor.x) must not stand on the kind icon" },
		{ Constraint::Disjoint,
		  { { "card_list.cursor.x", nullptr, 1 }, { "card_album.number.x", nullptr, 4 } },
		  0, "card_album: the cursor arrow (card_list.cursor.x) must not stand on the card number" },
		// (wave 8) a list's right column at least 2 past its left one: a tile for
		// the left entry, then the right entry's cursor
		{ Constraint::Less, { { "glossary.col0", nullptr, 0 }, { "glossary.col1", nullptr, 0 } }, 0,
		  "glossary.col0 must be left of glossary.col1" },
		{ Constraint::Disjoint, { { "glossary.col0", nullptr, 2 }, { "glossary.col1", nullptr, 1 } }, 0,
		  "glossary.col1 must be at least glossary.col0 + 2 (a tile for the left entry, then the right cursor)" },
		{ Constraint::Less, { { "card_menu.col0", nullptr, 0 }, { "card_menu.col1", nullptr, 0 } }, 0,
		  "card_menu.col0 must be left of card_menu.col1" },
		{ Constraint::Disjoint, { { "card_menu.col0", nullptr, 2 }, { "card_menu.col1", nullptr, 1 } }, 0,
		  "card_menu.col1 must be at least card_menu.col0 + 2 (a tile for the left entry, then the right cursor)" },
		{ Constraint::Less, { { "build_choice.col0", nullptr, 0 }, { "build_choice.col1", nullptr, 0 } }, 0,
		  "build_choice.col0 must be left of build_choice.col1" },
		{ Constraint::Disjoint, { { "build_choice.col0", nullptr, 2 }, { "build_choice.col1", nullptr, 1 } }, 0,
		  "build_choice.col1 must be at least build_choice.col0 + 2 (a tile for the left entry, then the right cursor)" },
	};
	return c;
}

bool Constraint::holds(const Table &t) const
{
	auto value = [&](const char *key) {
		const Field *f = find(key);
		return f ? t.get(f->id) : 0;
	};
	auto x0 = [&](const Span &s) { return value(s.x); };
	auto x1 = [&](const Span &s) { return value(s.x) + (s.w ? value(s.w) : s.tiles); };
	switch (kind) {
	case Less:
		return x0(spans[0]) < x0(spans[1]);
	case Within:
		for (const Span &s : spans)
			if (x1(s) > max)
				return false;
		return true;
	case Disjoint:
		for (size_t i = 0; i < spans.size(); ++i)
			for (size_t j = i + 1; j < spans.size(); ++j)
				if (x0(spans[i]) < x1(spans[j]) && x0(spans[j]) < x1(spans[i]))
					return false;
		return true;
	}
	return true;
}

std::string schema_json()
{
	auto q = [](const std::string &s) {
		std::string o = "\"";
		for (char c : s) {
			if (c == '"' || c == '\\')
				o += '\\';
			o += c;
		}
		return o + "\"";
	};
	std::string j = "{\n \"format\": \"cf2-layout-schema/1\",\n";
	j += " \"note\": \"generated from src/game/layout.cpp by cf2-menu-tests --write-schema; do not edit\",\n";
	j += " \"fields\": [\n";
	const std::vector<Field> &fs = fields();
	for (size_t i = 0; i < fs.size(); ++i) {
		const Field &f = fs[i];
		j += "  {\"key\": " + q(f.key) + ", \"rom\": " + std::to_string(f.rom) + ", \"min\": " + std::to_string(f.min) +
		     ", \"max\": " + std::to_string(f.max) + ", \"what\": " + q(f.what) + "}" + (i + 1 < fs.size() ? ",\n" : "\n");
	}
	j += " ],\n \"constraints\": [\n";
	const std::vector<Constraint> &cs = constraints();
	for (size_t i = 0; i < cs.size(); ++i) {
		const Constraint &c = cs[i];
		static const char *kinds[] = { "less", "within", "disjoint" };
		j += std::string("  {\"kind\": \"") + kinds[c.kind] + "\", ";
		if (c.kind == Constraint::Within)
			j += "\"max\": " + std::to_string(c.max) + ", ";
		j += "\"spans\": [";
		for (size_t k = 0; k < c.spans.size(); ++k) {
			const Constraint::Span &s = c.spans[k];
			j += "{\"x\": " + q(s.x);
			if (s.w)
				j += ", \"w\": " + q(s.w);
			else if (c.kind != Constraint::Less)
				j += ", \"tiles\": " + std::to_string(s.tiles);
			j += std::string("}") + (k + 1 < c.spans.size() ? ", " : "");
		}
		j += "], \"message\": " + q(c.message) + "}" + (i + 1 < cs.size() ? ",\n" : "\n");
	}
	j += " ],\n";
	j += " \"menu\": {\"key\": \"menu.<text id>\", \"id_max\": " + std::to_string(kMenuIdMax) +
	     ", \"window_cols\": " + std::to_string(menu::kWindowCols) + ", \"rows\": " + std::to_string(menu::kRows) +
	     ", \"members\": [\"auto\", \"links\", \"items\"], \"links\": [\"auto\", \"record\"],\n";
	j += "  \"item\": {\"x\": [0, " + std::to_string(menu::kWindowCols - 1) + "], \"y\": [0, " +
	     std::to_string(menu::kRows - 1) + "], \"width\": [0, " + std::to_string(menu::kWindowCols) + "], \"up\": [0, " +
	     std::to_string(kMenuLinkMax) + "], \"down\": [0, " + std::to_string(kMenuLinkMax) + "], \"left\": [0, " +
	     std::to_string(kMenuLinkMax) + "], \"right\": [0, " + std::to_string(kMenuLinkMax) + "]}},\n";
	j += " \"column_lists\": [";
	for (size_t i = 0; i < column_lists().size(); ++i) {
		const ColumnList &c = column_lists()[i];
		j += std::string(i ? ", " : "") + "{\"first_id\": " + std::to_string(c.first_id) + ", \"last_id\": " +
		     std::to_string(c.last_id) + ", \"row_tiles\": " + std::to_string(c.row_tiles) + ", \"col\": [" +
		     std::to_string(c.col[0]) + ", " + std::to_string(c.col[1]) + "], \"col_keys\": [" + q(c.col_key[0]) + ", " +
		     q(c.col_key[1]) + "]}";
	}
	j += "],\n";
	j += " \"checked_in_code_only\": \"check_card_fields (layout_cards.cpp): the card screens' fields together\"\n}\n";
	return j;
}

bool Table::check(std::string *err) const
{
	for (const Constraint &c : constraints())
		if (!c.holds(*this)) {
			if (err)
				*err = std::string("layout: ") + c.message;
			return false;
		}
	return check_card_fields(*this, err);  // (cards worker, wave 6)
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

const std::vector<ColumnList> &column_lists()
{
	// 0x247DFE: id = 0x15F + page (XIZ+0x59, 0 or 1); 0x247E0A: HL = 0x5B0D
	// (91 tiles, rows of 13). Second column: text column 7 (its cursor at 6),
	// seen on the glossary page (work/l10n/shots/wave5/glossary_options.png).
	// Text 41 (CARD MENU: 4 entries) and 44 (the deck build choice: 3 entries)
	// are drawn in the dialogue box (rows of 18) with the entries lined up by
	// U+3000 at columns 1 / 11 and 2 / 12; their cursors (drawn by the screens'
	// own code, 0x248BC0 and the build menu) stand one column left of each.
	static const std::vector<ColumnList> c = {
		{ 351, 352, 13, { 0, 7 }, { "glossary.col0", "glossary.col1" } },
		{ 41, 41, 18, { 1, 11 }, { "card_menu.col0", "card_menu.col1" } },
		{ 44, 44, 18, { 2, 12 }, { "build_choice.col0", "build_choice.col1" } },
	};
	return c;
}

ColumnList on_table(const ColumnList &cl, const Table &t)
{
	ColumnList out = cl;
	for (int k = 0; k < 2; ++k)
		if (const Field *f = find(cl.col_key[k]))
			out.col[k] = t.get(f->id);
	return out;
}

const ColumnList *column_list(int text_id)
{
	for (const ColumnList &c : column_lists())
		if (text_id >= c.first_id && text_id <= c.last_id)
			return &c;
	return nullptr;
}

const Table *active() { return g_active; }
void set_active(const Table *table) { g_active = table; }

int get(Id id) { return g_active ? g_active->get(id) : fields()[id].rom; }

} // namespace cf2::game::layout
