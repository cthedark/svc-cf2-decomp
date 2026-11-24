// SPDX-License-Identifier: MIT
#include "bot.h"

#include "game_view.h"
#include "policy.h"
#include "rom_data.h"

#include <cstring>
#include <map>
#include <sstream>

namespace cf2bot {

namespace {

// Logs each change of the perceived state; the input comes from the script.
class WatchBot final : public Bot {
public:
	WatchBot(std::FILE *log, bool brief) : m_log(log), m_brief(brief) {}
	uint8_t next(const Memory &mem, uint64_t frame, uint8_t scripted) override
	{
		if (!m_text.loaded()) {
			m_text.load(mem);
			m_cards.load(mem);
		}
		const GameView v = read_view(mem, m_text);
		std::string s;
		if (m_brief) {
			char b[160];
			// 0x4FE6: the scene number (scene start table 0x204B5D, exit table 0x204A65).
			std::snprintf(b, sizeof b, "scene %d txt %d menu %s%d cur %d |", mem.u8(0x4FE6), v.text_id,
			              v.menu_up ? "+" : "-", v.menu_id, v.menu_cursor);
			s = b;
			// Every task after the root: record:continuation, and its +0x38 byte (the
			// cursor of menus outside the story).
			for (int i = 1; i < v.chain_n; ++i) {
				std::snprintf(b, sizeof b, " %04X:%06X/%02X", unsigned(v.chain_task[size_t(i)]),
				              unsigned(v.chain_pc[size_t(i)]), mem.u8(v.chain_task[size_t(i)] + 0x38));
				s += b;
			}
		} else {
			s = v.summary(m_cards);
		}
		if (m_log && s != m_last) {
			std::fprintf(m_log, "%llu pad %02X | %s\n", static_cast<unsigned long long>(frame), scripted, s.c_str());
			m_last = s;
		}
		return scripted;
	}

private:
	std::FILE *m_log;
	bool m_brief;
	TextIndex m_text;
	CardTable m_cards;
	std::string m_last;
};

std::map<std::string, std::string> parse_options(const std::string &s)
{
	std::map<std::string, std::string> o;
	std::stringstream ss(s);
	std::string tok;
	while (std::getline(ss, tok, ',')) {
		if (tok.empty())
			continue;
		const auto eq = tok.find('=');
		if (eq == std::string::npos)
			o[tok] = "1";
		else
			o[tok.substr(0, eq)] = tok.substr(eq + 1);
	}
	return o;
}

const char *pad_name(uint8_t pad, char *buf)
{
	static const struct { uint8_t bit; const char *name; } names[] = {
		{ 0x01, "up" }, { 0x02, "down" }, { 0x04, "left" }, { 0x08, "right" },
		{ 0x10, "A" }, { 0x20, "B" }, { 0x40, "O" },
	};
	if (!pad)
		return "-";
	buf[0] = 0;
	for (auto &n : names) {
		if (pad & n.bit) {
			if (buf[0])
				std::strcat(buf, "+");
			std::strcat(buf, n.name);
		}
	}
	return buf;
}

} // namespace

std::unique_ptr<Bot> make_bot(const std::string &spec, std::FILE *log, std::string *err)
{
	const auto colon = spec.find(':');
	const std::string name = spec.substr(0, colon);
	const auto opts = parse_options(colon == std::string::npos ? "" : spec.substr(colon + 1));
	if (name == "watch")
		return std::make_unique<WatchBot>(log, opts.count("brief") > 0);
	if (name == "story" || name == "duel") {
		PolicyOptions po;
		po.duel_only = name == "duel";
		for (auto &[k, v] : opts) {
			if (k == "goal") po.goal = v;
			else if (k == "seed") po.seed = uint32_t(std::stoul(v));
			else if (k == "verbose") po.verbose = std::stoi(v);
			else if (k == "maxduels") po.max_duels = std::stoi(v);
			else if (k == "after") po.after = std::stoull(v);
			else if (k == "freeduels") po.free_duels = std::stoi(v);
			else if (k == "deck") po.build_deck = std::stoi(v) != 0;
			else if (k == "save") po.save = std::stoi(v) != 0;
			else if (k == "saveat") po.save_at = std::stoull(v);
			else if (k == "hints") po.hints = std::stoi(v) != 0;
			else if (k == "grind") po.grind = std::stoi(v);
			else if (k == "freeup") po.free_up = std::stoi(v);
			else if (k == "freemin") po.free_min = std::stoi(v);
			else if (k == "album") po.album = std::stoi(v) != 0;
			else if (k == "buildnow") po.build_now = std::stoi(v) != 0;
			else if (k == "trades") po.trades = std::stoi(v);
			else if (k == "shopany") po.shop_any = std::stoi(v) != 0;
			else if (k == "retrade") po.retrade = std::stoi(v);
			else if (k == "dumpfrom") po.dump_from = std::stoull(v);
			else if (k == "dumpto") po.dump_to = std::stoull(v);
			else if (k == "dumppath") po.dump_path = v;
			else {
				if (err)
					*err = "unknown bot option " + k;
				return nullptr;
			}
		}
		return make_policy_bot(po, log);
	}
	if (err)
		*err = "unknown bot '" + name + "' (watch, story, duel)";
	return nullptr;
}

bool ScriptRecorder::open(const std::string &path, const std::string &header)
{
	m_f = std::fopen(path.c_str(), "w");
	if (!m_f)
		return false;
	std::fprintf(m_f, "# %s\n", header.c_str());
	return true;
}

void ScriptRecorder::frame(uint64_t frame, uint8_t pad)
{
	m_last_frame = frame;
	if (!m_f || int(pad) == m_last)
		return;
	char buf[64];
	std::fprintf(m_f, "%llu %s\n", static_cast<unsigned long long>(frame), pad_name(pad, buf));
	m_last = pad;
}

void ScriptRecorder::close(uint64_t frames)
{
	if (!m_f)
		return;
	std::fprintf(m_f, "# end: frame %llu\n", static_cast<unsigned long long>(frames));
	std::fclose(m_f);
	m_f = nullptr;
}

} // namespace cf2bot
