// Herzensband - (1.2) translations: every text Heartbound shows can come from a language file.
//
// Data\SKSE\Plugins\Herzensband\Translations\<LANGUAGE>.json   (LANGUAGE = the game's sLanguage, e.g. GERMAN, FRENCH)
// { "English text": "translated text", ... }  - missing entries simply stay English.
// A file Translations\language.txt with one word (e.g. GERMAN) picks the language regardless of the game's own.
// (1.2.5) or <LANGUAGE>.txt: one line per text, English text <TAB> translated text (UTF-8 or UTF-16, like MCM files).
//
// The English text itself is the key: the code keeps its English strings, and the texts are translated where they
// reach the screen (menu pages, questions, messages, notes). Placeholders: {n} the person's name, {he} {him} {his}
// {He} {His} {himself} pronouns, {0} {1} values; {male|female} picks a word by the person's sex (for languages
// whose words change with it). The voice recordings stay English - only what is written on screen changes.
#include "HB.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_set>
#include <algorithm>
#include <vector>
#include <memory>
#include <mutex>
#include "PolyglotAPI.h"

namespace HB
{
	namespace
	{
		using Table = std::unordered_map<std::string, std::string>;
		Table g_tr;   // built here by LangLoad (main thread only); the readers use the published copy below
		std::string g_lang = "ENGLISH";
		// (1.2.7) the language can change while the game runs (In-Game Translation Framework): readers on every thread
		// take the published table, a reload builds a new one and swaps it in
		std::shared_ptr<const Table> g_pub = std::make_shared<const Table>();
		std::mutex g_pubLock;
		std::shared_ptr<const Table> Pub() { std::scoped_lock l(g_pubLock); return g_pub; }
		// (1.2.7) the framework's table for Heartbound (its own files in Polyglot\Heartbound). Heartbound's own
		// translation (Herzensband\Translations, language.txt, older files) always wins over it, text by text - also when
		// the framework says ENGLISH. No framework, or switched OFF: this stays empty and everything is as before.
		Table g_fw;
		std::string g_fwLang;   // language the framework has in effect for Heartbound ("" = no framework)
		std::string g_ownLang = "ENGLISH";
		Polyglot::IV1* g_tf = nullptr;
		constexpr const char* kTfMod = "Heartbound";

		// the few words the pages themselves draw (menu.html): they get their translation sent once
		constexpr const char* kPageWords[] = { "Affection", "Trust", "Desire", "Jealousy", "Fear of you", "Friendship", "Contentment",
			"Nature:", "Likes:", "Attraction to you:", "(not interested)", "Other partners:", "Together for:", "day", "days", "Wishes for:",
			"Your charm", "How fearsome you look", "Partners:", "Date", "On", "Off", "Select", "Value", "Choose", "Back" };

		void SkipWs(const std::string& s, size_t& i) { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i; }

		void PutUtf8(std::string& o, std::uint32_t cp)
		{
			if (cp < 0x80) o += static_cast<char>(cp);
			else if (cp < 0x800) { o += static_cast<char>(0xC0 | (cp >> 6)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
			else if (cp < 0x10000) { o += static_cast<char>(0xE0 | (cp >> 12)); o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
			else { o += static_cast<char>(0xF0 | (cp >> 18)); o += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
		}

		// a JSON string starting at s[i] == '"'; i ends after the closing quote
		bool ReadStr(const std::string& s, size_t& i, std::string& out)
		{
			out.clear();
			if (i >= s.size() || s[i] != '"') return false;
			for (++i; i < s.size(); ++i) {
				const char c = s[i];
				if (c == '"') { ++i; return true; }
				if (c != '\\') { out += c; continue; }
				if (++i >= s.size()) return false;
				switch (s[i]) {
				case 'n': out += '\n'; break;
				case 't': out += '\t'; break;
				case 'r': break;
				case 'b': case 'f': break;
				case 'u': {
					if (i + 4 >= s.size()) return false;
					std::uint32_t cp = std::stoul(s.substr(i + 1, 4), nullptr, 16);
					i += 4;
					if (cp >= 0xD800 && cp < 0xDC00 && i + 6 < s.size() && s[i + 1] == '\\' && s[i + 2] == 'u') {   // surrogate pair
						const std::uint32_t lo = std::stoul(s.substr(i + 3, 4), nullptr, 16);
						cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
						i += 6;
					}
					PutUtf8(out, cp);
					break;
				}
				default: out += s[i];   // \" \\ \/
				}
			}
			return false;
		}

		std::string JsEsc(const std::string& s)
		{
			std::string o;
			for (unsigned char c : s) {
				switch (c) {
				case '"': o += "\\\""; break;
				case '\\': o += "\\\\"; break;
				case '\n': o += "\\n"; break;
				case '\r': break;
				case '\t': o += ' '; break;
				default: if (c >= 0x20) o += static_cast<char>(c);
				}
			}
			return o;
		}

		std::string ReadFile(const std::filesystem::path& p)
		{
			std::ifstream f(p, std::ios::binary);
			if (!f) return {};
			std::stringstream ss;
			ss << f.rdbuf();
			std::string s = ss.str();
			if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF && static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF) s.erase(0, 3);
			return s;
		}

		std::string Upper(std::string s)
		{
			for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
			while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\n' || s.back() == '\t')) s.pop_back();
			while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(0, 1);
			return s;
		}
	}

	namespace
	{
		// (1.2.5) Skyrim's own words in Han characters (with kana: Japanese)? Many Chinese / Japanese players keep
		// sLanguage=ENGLISH and patch the game's texts. One race name was not enough (reported: a Chinese game with an
		// English Nord race at data load) - every race and the first named people are counted.
		const char* DetectCJK()
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			if (!dh) return nullptr;
			int han = 0, kana = 0, seen = 0;
			auto look = [&](const char* name) {
				if (!name || !*name) return;
				++seen;
				bool h = false, k = false;
				const std::string nm = name;
				for (size_t i = 0; i + 2 < nm.size(); ++i) {
					const auto c0 = static_cast<unsigned char>(nm[i]);
					if (c0 < 0xE0 || c0 >= 0xF0) continue;   // 3-byte UTF-8: the CJK ranges
					const std::uint32_t cp = ((c0 & 0x0F) << 12) | ((static_cast<unsigned char>(nm[i + 1]) & 0x3F) << 6) | (static_cast<unsigned char>(nm[i + 2]) & 0x3F);
					if (cp >= 0x3040 && cp <= 0x30FF) k = true;
					else if (cp >= 0x4E00 && cp <= 0x9FFF) h = true;
					i += 2;
				}
				han += h; kana += k;
			};
			for (auto r : dh->GetFormArray<RE::TESRace>()) if (r) look(r->GetFullName());
			int npcs = 0;
			for (auto n : dh->GetFormArray<RE::TESNPC>()) {
				if (!n || !n->GetFullName() || !*n->GetFullName()) continue;
				look(n->GetFullName());
				if (++npcs >= 400) break;
			}
			// (1.2.7) a share, not a count: an English game with a few mods named in Chinese (40 of 1150 names seen on
			// 27.12.) is no Chinese game. A translated game has most of its names in CJK characters.
			const bool cjk = seen > 0 && (han + kana) * 10 >= seen * 3;   // at least 30 %
			const char* guess = !cjk ? nullptr : (kana * 10 >= seen) ? "JAPANESE" : "CHINESE";
			spdlog::info("language check: {} names, {} with Han characters, {} with kana -> {}", seen, han, kana, guess ? guess : "not CJK");
			return guess;
		}

		bool HasFile(const std::filesystem::path& dir, const std::string& lang)
		{
			return std::filesystem::exists(dir / (lang + ".json")) || std::filesystem::exists(dir / (lang + ".txt"));
		}

		// { "English text": "translated text", ... }
		void ParseJson(const std::string& lang, const std::string& s, const std::string& from, Table& into)
		{
			if (s.empty()) return;
			size_t i = 0, bad = 0;
			SkipWs(s, i);
			if (i >= s.size() || s[i] != '{') { spdlog::warn("language {}: {} is not a JSON object - ignored", lang, from); return; }
			++i;
			std::string k, v;
			while (i < s.size()) {
				SkipWs(s, i);
				if (i < s.size() && s[i] == '}') break;
				if (i < s.size() && s[i] == ',') { ++i; continue; }
				if (!ReadStr(s, i, k)) { ++bad; break; }
				SkipWs(s, i);
				if (i >= s.size() || s[i] != ':') { ++bad; break; }
				++i;
				SkipWs(s, i);
				if (!ReadStr(s, i, v)) { ++bad; break; }
				if (!v.empty() && v != k && !k.starts_with("_")) into[k] = v;   // "_comment" style keys are notes for translators
			}
			if (bad) spdlog::warn("language {}: {} stops being readable at character {} - entries up to there are used", lang, from, i);
		}
		void ReadJson(const std::string& lang, const std::filesystem::path& path) { ParseJson(lang, ReadFile(path), path.string(), g_tr); }

		// (1.2.5) the same as a plain list, like Skyrim's MCM translation files: one line per text,
		// English text <TAB> translated text. UTF-8 or UTF-16 (as Skyrim's own Interface\Translations files are).
		// \n stands for a line break. Empty lines and lines starting with # are skipped. Its entries win over the .json.
		void ReadTxt(const std::string& lang, const std::filesystem::path& path, Table& into = g_tr)
		{
			std::string raw;
			{
				std::ifstream f(path, std::ios::binary);
				if (!f) return;
				std::stringstream ss; ss << f.rdbuf(); raw = ss.str();
			}
			std::string s;
			if (raw.size() >= 2 && static_cast<unsigned char>(raw[0]) == 0xFF && static_cast<unsigned char>(raw[1]) == 0xFE) {   // UTF-16 LE
				for (size_t i = 2; i + 1 < raw.size(); i += 2) {
					std::uint32_t cp = static_cast<unsigned char>(raw[i]) | (static_cast<unsigned char>(raw[i + 1]) << 8);
					if (cp >= 0xD800 && cp < 0xDC00 && i + 3 < raw.size()) {
						const std::uint32_t lo = static_cast<unsigned char>(raw[i + 2]) | (static_cast<unsigned char>(raw[i + 3]) << 8);
						cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
						i += 2;
					}
					PutUtf8(s, cp);
				}
			} else {
				s = std::move(raw);
				if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF && static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF) s.erase(0, 3);
			}
			auto unesc = [](std::string t) {
				for (size_t p = t.find("\\n"); p != std::string::npos; p = t.find("\\n", p + 1)) t.replace(p, 2, "\n");
				return t;
			};
			size_t n = 0, noTab = 0;
			std::istringstream in(s);
			std::string line;
			while (std::getline(in, line)) {
				if (!line.empty() && line.back() == '\r') line.pop_back();
				if (line.empty() || line[0] == '#') continue;
				const size_t tab = line.find('\t');
				if (tab == std::string::npos) { ++noTab; continue; }
				const std::string k = unesc(line.substr(0, tab)), v = unesc(line.substr(tab + 1));
				if (!v.empty() && v != k && !k.starts_with("_")) { into[k] = v; ++n; }   // "_name", "_by": notes for the switch
			}
			spdlog::info("language {}: {} lines read from {}{}", lang, n, path.filename().string(), noTab ? " (" + std::to_string(noTab) + " lines without a tab skipped)" : std::string());
		}

		bool g_explicit = false;
		bool g_loaded = false;     // LangLoad has run once (Polyglot's first answer comes before it)   // language.txt or a file for the INI language: nothing to guess
	}

	// the readers' table: the framework's texts, Heartbound's own on top (own / external translation wins)
	static void Publish()
	{
		auto t = std::make_shared<Table>(g_fw);
		for (const auto& [k, v] : g_tr) (*t)[k] = v;
		const std::string lang = !g_tr.empty() ? g_ownLang : !g_fw.empty() ? g_fwLang : g_ownLang;
		std::scoped_lock l(g_pubLock);
		g_pub = std::move(t);
		g_lang = lang;
	}

	void LangLoad()
	{
		g_loaded = true;
		g_tr.clear();
		const std::filesystem::path dir = "Data\\SKSE\\Plugins\\Herzensband\\Translations";
		std::string lang = Upper(ReadFile(dir / "language.txt"));
		g_explicit = !lang.empty();
		const bool fromTxt = g_explicit;
		if (lang.empty()) {
			if (auto ini = RE::INISettingCollection::GetSingleton())
				if (auto s = ini->GetSetting("sLanguage:General"); s && s->GetString()) lang = Upper(s->GetString());
		}
		if (lang.empty()) lang = "ENGLISH";
		if (HasFile(dir, lang)) g_explicit = true;
		// (1.2.2) no file for the INI language: Skyrim's own words decide
		if (!g_explicit) {
			if (const char* guess = DetectCJK(); guess && HasFile(dir, guess)) {
				spdlog::info("language {}: no file, but Skyrim's own texts are {} - using {}", lang, guess, guess);
				lang = guess;
			}
		}
		// (1.2.7) the shipped translations (Chinese) lie in both places: the old one for older setups and the CJK guess,
		// Polyglot's folder for its menu. Has the player picked a language for Heartbound in Polyglot, the old copy steps
		// back - it is the same file, not a translation of the player's own (a changed file still wins, as always).
		const std::filesystem::path pgDir = "Data\\SKSE\\Plugins\\Polyglot\\Heartbound";
		auto same = [&](const char* ext) { const auto a = ReadFile(dir / (lang + ext)); return a.empty() || a == ReadFile(pgDir / (lang + ext)); };
		const char* pick = g_tf ? g_tf->GetSetting(kTfMod) : nullptr;
		const char* now = g_tf ? g_tf->GetLanguage(kTfMod) : nullptr;
		const bool polyglotDecides = g_tf && !fromTxt && HasFile(dir, lang) && same(".json") && same(".txt") && pick && now &&
		                             _stricmp(pick, "AUTO") != 0 && _stricmp(now, "OFF") != 0;
		if (polyglotDecides)
			spdlog::info("language {}: the bundled copy steps back - Polyglot is set to {} for Heartbound", lang, pick);
		else {
			ReadJson(lang, dir / (lang + ".json"));
			ReadTxt(lang, dir / (lang + ".txt"));
		}
		// (1.2.7) Heartbound's own translations (German) ship in Polyglot's folder, so Polyglot can switch them. Without
		// Polyglot Heartbound reads that file itself for the game's language - a German game is German either way.
		if (g_tr.empty() && !g_tf) {
			const std::filesystem::path pg = "Data\\SKSE\\Plugins\\Polyglot\\Heartbound";
			ReadJson(lang, pg / (lang + ".json"));
			ReadTxt(lang, pg / (lang + ".txt"));
			if (!g_tr.empty()) spdlog::info("language {}: Heartbound's bundled translation (no Polyglot installed)", lang);
		}
		g_ownLang = lang;
		Publish();
		if (g_tf) g_tf->SetExternalNote(kTfMod, g_tr.empty() ? "" : ("Herzensband\\Translations (" + lang + ") has priority").c_str());
		if (g_tr.empty()) {
			if (!g_fw.empty()) spdlog::info("language {}: no translation file of Heartbound's own - the framework's {} is used", lang, g_fwLang);
			else spdlog::info("language {}: no translation file, Heartbound stays English", lang);
			return;
		}
		if (!g_fw.empty()) spdlog::info("language {}: {} translated texts, they win over the framework's {}", lang, g_tr.size(), g_fwLang);
		else spdlog::info("language {}: {} translated texts", lang, g_tr.size());
	}

	// (1.2.5) once a save has loaded every translation patch has run (some put their texts in after data load):
	// still English with nothing chosen - look at Skyrim's words once more
	void LangRecheck()
	{
		static bool done = false;
		if (done) return;
		done = true;
		if (!g_tr.empty() || g_explicit) return;
		spdlog::info("language: checking Skyrim's texts again after loading");
		LangLoad();
	}

	// (1.2.7) In-Game Translation Framework: the language it has in effect for Heartbound (main thread, once right
	// after Register and on every change, also OFF). Its table goes under Heartbound's own translation.
	void LangFramework(const char* language)
	{
		g_fwLang = Upper(language ? language : "");   // compare without case ("off" can come back as written elsewhere)
		g_fw.clear();
		if (g_loaded) LangLoad();   // whether the bundled copy steps back depends on the choice in Polyglot
		if (g_tf && g_fwLang != "OFF" && g_fwLang != "ENGLISH")
			ParseJson(g_fwLang, g_tf->GetTableJson(kTfMod) ? g_tf->GetTableJson(kTfMod) : "", "the framework's table", g_fw);
		// Polyglot drops texts whose {he}/{him} became {er|sie}/{ihn|sie} (German needs the case, one word per pronoun
		// cannot do it). Heartbound's own bundled file has them - fill in what Polyglot left out, never replace its texts.
		size_t filled = 0;
		if (!g_fw.empty()) {
			Table own;
			const std::filesystem::path pg = "Data\\SKSE\\Plugins\\Polyglot\\Heartbound";
			ParseJson(g_fwLang, ReadFile(pg / (g_fwLang + ".json")), "Heartbound's bundled file", own);
			ReadTxt(g_fwLang, pg / (g_fwLang + ".txt"), own);
			for (auto& [k, v] : own) filled += g_fw.try_emplace(k, v).second ? 1 : 0;
		}
		Publish();
		if (filled) spdlog::info("language: {} texts with gender forms filled in from Heartbound's bundled {}.json", filled, g_fwLang);
		spdlog::info("language: Polyglot says {} for Heartbound ({} texts{}) - {} texts in effect", g_fwLang, g_fw.size(),
			g_tr.empty() ? "" : ", Heartbound's own " + g_ownLang + " translation wins", Pub()->size());
	}

	void LangConnectFramework(Polyglot::LanguageCallback cb)
	{
		g_tf = Polyglot::Get();
		if (!g_tf) { spdlog::info("language: no Polyglot (translation framework) - Heartbound's own language choice"); return; }
		// the MCM page (SkyUI $ texts from Interface\Translations) only changes after a restart; pages, HUD and lines live
		const bool ok = g_tf->Register(kTfMod, "Heartbound", "MCM page", cb, nullptr);
		spdlog::info("language: Polyglot (translation framework) {}", ok ? "connected" : "refused the registration");
		if (!ok) g_tf = nullptr;
	}

	bool LangActive() { return !Pub()->empty(); }
	std::string LangName() { std::scoped_lock l(g_pubLock); return g_lang; }

	std::string Tr(const std::string& s)
	{
		if (s.empty()) return s;
		const auto tr = Pub();
		if (tr->empty()) return s;
		if (auto it = tr->find(s); it != tr->end()) return it->second;
		return s;
	}

	std::string Tf(const char* tmpl, std::initializer_list<std::string> args)
	{
		std::string s = Tr(tmpl);
		size_t n = 0;
		for (const auto& a : args) {
			const std::string k = "{" + std::to_string(n++) + "}";
			for (size_t p = s.find(k); p != std::string::npos; p = s.find(k, p + a.size())) s.replace(p, k.size(), a);
		}
		return s;
	}

	std::string TrGender(std::string s, bool female)
	{
		// {word for a man|word for a woman}: only braces that hold a '|' and no other brace
		for (size_t b = s.find('{'); b != std::string::npos; b = s.find('{', b + 1)) {
			const size_t e = s.find('}', b);
			if (e == std::string::npos) break;
			const size_t bar = s.find('|', b);
			if (bar == std::string::npos || bar > e || s.find('{', b + 1) < e) continue;
			const std::string pick = female ? s.substr(bar + 1, e - bar - 1) : s.substr(b + 1, bar - b - 1);
			s.replace(b, e - b + 1, pick);
		}
		return s;
	}

	std::string TrJson(const std::string& json)
	{
		const auto tr = Pub();
		if (tr->empty()) return json;
		// the values that are ids, names or keys stay as they are
		static const std::unordered_set<std::string> skip = { "type", "page", "id", "kind", "key", "moodKey", "name", "k", "unit" };
		std::string out;
		out.reserve(json.size() + json.size() / 4);
		std::string lastKey, str;
		size_t i = 0;
		while (i < json.size()) {
			if (json[i] != '"') { out += json[i++]; continue; }
			const size_t start = i;
			if (!ReadStr(json, i, str)) { out.append(json, start, std::string::npos); break; }
			size_t j = i;
			SkipWs(json, j);
			if (j < json.size() && json[j] == ':') {   // a key
				lastKey = str;
				out.append(json, start, i - start);
				continue;
			}
			if (skip.contains(lastKey)) { out.append(json, start, i - start); continue; }
			auto it = tr->find(str);
			if (it == tr->end()) { out.append(json, start, i - start); continue; }
			out += '"';
			out += JsEsc(it->second);
			out += '"';
		}
		return out;
	}

	std::string LangPageWords()
	{
		std::string o = "{";
		bool first = true;
		const auto tr = Pub();
		for (auto w : kPageWords) {
			auto it = tr->find(w);
			if (it == tr->end()) continue;
			o += (first ? "\"" : ",\"") + JsEsc(w) + "\":\"" + JsEsc(it->second) + "\"";
			first = false;
		}
		return o + "}";
	}

	// test: the text values of a page (translated already) that are no translation - what still shows in English
	std::vector<std::string> LangLeftovers(const std::string& json)
	{
		static const std::unordered_set<std::string> skip = { "type", "page", "id", "kind", "key", "moodKey", "name", "k", "unit" };
		std::unordered_set<std::string> done;
		for (auto& [k, v] : *Pub()) done.insert(v);
		std::vector<std::string> out;
		std::string lastKey, str;
		size_t i = 0;
		while (i < json.size()) {
			if (json[i] != '"') { ++i; continue; }
			if (!ReadStr(json, i, str)) break;
			size_t j = i;
			SkipWs(json, j);
			if (j < json.size() && json[j] == ':') { lastKey = str; continue; }
			if (skip.contains(lastKey) || done.contains(str)) continue;
			if (std::ranges::none_of(str, [](unsigned char c) { return std::isalpha(c); })) continue;
			out.push_back(lastKey + ": " + str);
		}
		return out;
	}
}
