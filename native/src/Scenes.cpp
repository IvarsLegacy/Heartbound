// Heartbound - the player's own scene choice: every OStim scene file is read once, sorted into categories
// (kiss, hug, hold close, hold hands, carry, dance, cuddle). Ticked scenes are played; none ticked = automatic choice.
#include "HB.h"

#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace HB
{
	namespace
	{
		// ------------------------------------------------------------ a small JSON reader (scene files only)
		struct J
		{
			enum T { kNull, kStr, kNum, kBool, kArr, kObj } t = kNull;
			std::string s;
			std::vector<J> a;
			std::vector<std::pair<std::string, J>> o;
			const J* get(const char* k) const
			{
				for (auto& [key, v] : o)
					if (_stricmp(key.c_str(), k) == 0) return &v;
				return nullptr;
			}
		};

		struct Parser
		{
			const std::string& d;
			size_t i = 0;
			void ws()
			{
				for (;;) {
					while (i < d.size() && std::isspace(static_cast<unsigned char>(d[i]))) ++i;
					if (i + 1 < d.size() && d[i] == '/' && d[i + 1] == '/') { while (i < d.size() && d[i] != '\n') ++i; continue; }
					break;
				}
			}
			std::string str()
			{
				std::string out;
				++i;
				while (i < d.size() && d[i] != '"') {
					if (d[i] == '\\' && i + 1 < d.size()) { ++i; out += d[i] == 'n' ? '\n' : d[i]; }
					else out += d[i];
					++i;
				}
				++i;
				return out;
			}
			J val(int depth = 0)
			{
				J v;
				ws();
				if (i >= d.size() || depth > 40) return v;
				const char c = d[i];
				if (c == '"') { v.t = J::kStr; v.s = str(); }
				else if (c == '{') {
					v.t = J::kObj; ++i;
					for (;;) {
						ws();
						if (i >= d.size()) break;
						if (d[i] == '}') { ++i; break; }
						if (d[i] == ',') { ++i; continue; }
						if (d[i] != '"') { ++i; continue; }
						std::string k = str();
						ws();
						if (i < d.size() && d[i] == ':') ++i;
						v.o.emplace_back(std::move(k), val(depth + 1));
						if (v.o.size() > 200000) { i = d.size(); break; }
					}
				} else if (c == '[') {
					v.t = J::kArr; ++i;
					for (;;) {
						ws();
						if (i >= d.size()) break;
						if (d[i] == ']') { ++i; break; }
						if (d[i] == ',') { ++i; continue; }
						// (1.2.5) every turn must move on: a broken file (a '}' inside a list, too deep nesting) used to add
						// empty entries forever until memory ran out (crash before the main menu)
						const size_t before = i;
						v.a.push_back(val(depth + 1));
						if (i == before) { v.a.pop_back(); ++i; }
						if (v.a.size() > 200000) { i = d.size(); break; }
					}
				} else {
					v.t = J::kNum;
					while (i < d.size() && d[i] != ',' && d[i] != '}' && d[i] != ']' && !std::isspace(static_cast<unsigned char>(d[i]))) v.s += d[i++];
					if (v.s == "true" || v.s == "false") v.t = J::kBool;
				}
				return v;
			}
		};

		std::string Lower(std::string s) { for (auto& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch))); return s; }

		struct Scene
		{
			std::string id, name, pack, furniture;
			std::set<std::string> tags, actions;
		};
		std::vector<Scene> g_scenes;
		std::map<std::string, std::vector<int>> g_byCat;          // category -> indices into g_scenes
		std::map<std::string, std::set<std::string>> g_chosen;    // category -> ticked scene ids
		bool g_loaded = false;

		const std::set<std::string> kSexual = { "vaginalsex", "analsex", "blowjob", "cunnilingus", "handjob", "fingering", "tribbing", "boobjob", "footjob",
			"rubbingpenisagainstface", "deepthroat", "anilingus", "thighjob", "grindingthigh", "grindingobject", "lickingnipples", "lickingpenis",
			"lickingtesticles", "suckingnipples", "rimjob", "femalemasturbation", "malemasturbation", "gropingbreast", "gropingbutt", "gropingthigh",
			"rubbingclitoris", "vaginalfingering", "analfingering", "grindingpenis", "mounting", "holdingpenis", "stroking" };

		std::filesystem::path Root()
		{
			wchar_t exe[MAX_PATH]{};
			GetModuleFileNameW(nullptr, exe, MAX_PATH);
			return std::filesystem::path(exe).parent_path() / "Data";
		}
		std::filesystem::path ChoicePath() { return Root() / "SKSE" / "Plugins" / "Herzensband" / "scenes.ini"; }

		bool Has(const Scene& s, std::initializer_list<const char*> words)
		{
			for (auto w : words)
				if (s.actions.contains(w) || s.tags.contains(w)) return true;
			return false;
		}
		bool NameHas(const Scene& s, const char* w) { return Lower(s.id + " " + s.name).find(w) != std::string::npos; }

		void Sort(int idx)
		{
			const Scene& s = g_scenes[idx];
			const bool noFurn = s.furniture.empty() || s.furniture == "none";
			if (Has(s, { "dance" })) { g_byCat["dance"].push_back(idx); return; }
			if (NameHas(s, "carry")) { g_byCat["carry"].push_back(idx); return; }
			const bool kiss = std::ranges::any_of(s.actions, [](const std::string& x) { return x.find("kiss") != std::string::npos; });
			const bool hugging = Has(s, { "hug", "hugging", "cuddling", "embracing", "holding" });
			if (Has(s, { "spooning" }) || (hugging && !noFurn)) { g_byCat["cuddle"].push_back(idx); return; }
			if (!noFurn) return;
			if (NameHas(s, "hand") && (NameHas(s, "hold") || NameHas(s, "holding"))) g_byCat["hands"].push_back(idx);
			if (kiss) g_byCat["kiss"].push_back(idx);
			else if (hugging) { g_byCat["hug"].push_back(idx); g_byCat["embrace"].push_back(idx); }
		}

		void SaveChoice()
		{
			std::error_code ec;
			std::filesystem::create_directories(ChoicePath().parent_path(), ec);
			std::ofstream f(ChoicePath(), std::ios::trunc);
			f << "; Heartbound - scenes you picked per category (empty = automatic). Edit in game: Settings > Scenes\n";
			for (auto& [cat, ids] : g_chosen) {
				f << cat << '=';
				bool first = true;
				for (auto& id : ids) { f << (first ? "" : ",") << id; first = false; }
				f << '\n';
			}
		}

		void LoadChoice()
		{
			std::ifstream f(ChoicePath());
			std::string line;
			while (std::getline(f, line)) {
				if (line.empty() || line[0] == ';') continue;
				const auto p = line.find('=');
				if (p == std::string::npos) continue;
				auto& set = g_chosen[line.substr(0, p)];
				std::stringstream ss(line.substr(p + 1));
				std::string id;
				while (std::getline(ss, id, ','))
					if (!id.empty()) set.insert(id);
			}
		}
	}

	const std::vector<std::pair<std::string, std::string>>& SceneCategories()
	{
		static const std::vector<std::pair<std::string, std::string>> c = {
			{ "kiss", "Kiss" }, { "hug", "Hug" }, { "embrace", "Hold close" }, { "hands", "Hold hands" },
			{ "carry", "Carry in your arms" }, { "dance", "Dance" }, { "cuddle", "Cuddle (bed, bench …)" } };
		return c;
	}

	void LoadSceneCatalog()
	{
		g_scenes.clear(); g_byCat.clear(); g_chosen.clear();
		const auto dir = Root() / "SKSE" / "Plugins" / "OStim" / "scenes";
		std::error_code ec;
		for (auto it = std::filesystem::recursive_directory_iterator(dir, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
			if (!it->is_regular_file() || Lower(it->path().extension().string()) != ".json") continue;
			// (1.2.5) one broken or huge scene file must never stop the game: skip it and say which one
			if (it->file_size(ec) > 4 * 1024 * 1024 || ec) { spdlog::info("scenes: skipped {} (too big or unreadable)", it->path().filename().string()); ec.clear(); continue; }
			J root;
			try {
				std::ifstream f(it->path(), std::ios::binary);
				std::string data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
				Parser p{ data };
				root = p.val();
			} catch (const std::exception& e) {
				spdlog::info("scenes: skipped {} ({})", it->path().filename().string(), e.what());
				continue;
			}
			if (root.t != J::kObj) continue;
			const J* actors = root.get("actors");
			if (!actors || actors->a.size() != 2) continue;
			Scene s;
			s.id = it->path().stem().string();
			if (const J* n = root.get("name")) s.name = n->s;
			if (const J* m = root.get("modpack")) s.pack = m->s;
			if (const J* fu = root.get("furniture")) s.furniture = Lower(fu->s);
			if (const J* t = root.get("tags")) for (auto& x : t->a) s.tags.insert(Lower(x.s));
			bool sexual = false;
			if (const J* ac = root.get("actions"))
				for (auto& x : ac->a)
					if (const J* ty = x.get("type")) {
						const auto ty2 = Lower(ty->s);
						s.actions.insert(ty2);
						if (kSexual.contains(ty2)) sexual = true;
					}
			if (sexual || s.tags.contains("sexual")) continue;
			g_scenes.push_back(std::move(s));
			Sort(static_cast<int>(g_scenes.size()) - 1);
		}
		for (auto& [cat, v] : g_byCat)
			std::ranges::sort(v, [](int x, int y) { return Lower(g_scenes[x].pack + g_scenes[x].name) < Lower(g_scenes[y].pack + g_scenes[y].name); });
		LoadChoice();
		g_loaded = true;
		std::string counts;
		for (auto& [k, label] : SceneCategories()) counts += k + " " + std::to_string(g_byCat[k].size()) + "  ";
		spdlog::info("scenes: {} tender scenes read - {}", g_scenes.size(), counts);
	}

	// a ticked scene of this category, "" = Heartbound decides; with furniture: "id|bed"
	std::string PickUserScene(const std::string& cat)
	{
		auto it = g_chosen.find(cat);
		if (it == g_chosen.end() || it->second.empty()) return "";
		std::vector<std::string> ids(it->second.begin(), it->second.end());
		const std::string id = ids[static_cast<size_t>(Rand01() * ids.size()) % ids.size()];
		for (auto& s : g_scenes)
			if (s.id == id) return s.furniture.empty() || s.furniture == "none" ? id : id + "|" + s.furniture;
		return id;
	}

	int ChosenCount(const std::string& cat) { auto it = g_chosen.find(cat); return it == g_chosen.end() ? 0 : static_cast<int>(it->second.size()); }
	int CandidateCount(const std::string& cat) { auto it = g_byCat.find(cat); return it == g_byCat.end() ? 0 : static_cast<int>(it->second.size()); }

	void ToggleUserScene(const std::string& cat, const std::string& id)
	{
		auto& set = g_chosen[cat];
		if (!set.erase(id)) set.insert(id);
		SaveChoice();
	}
	void ClearUserScenes(const std::string& cat) { g_chosen[cat].clear(); SaveChoice(); }

	// for the menu: name, mod pack / furniture, ticked
	std::vector<std::tuple<std::string, std::string, std::string, bool>> SceneList(const std::string& cat)
	{
		std::vector<std::tuple<std::string, std::string, std::string, bool>> out;
		auto it = g_byCat.find(cat);
		if (it == g_byCat.end()) return out;
		const auto& chosen = g_chosen[cat];
		for (int i : it->second) {
			const auto& s = g_scenes[i];
			std::string hint = (s.pack.empty() ? std::string("OStim") : s.pack) + " · " + s.id;
			if (!s.furniture.empty() && s.furniture != "none") hint += " · " + Tf("needs {0}", { s.furniture });
			out.emplace_back(s.id, s.name.empty() ? s.id : s.name, hint, chosen.contains(s.id));
		}
		// your ticked scenes on top
		std::ranges::stable_partition(out, [](const auto& e) { return std::get<3>(e); });
		return out;
	}

	// ================================================================ workplaces: other mods offer a job for your partner
	// Data/SKSE/Plugins/Herzensband/Workplaces/*.json:
	//   { "name": "My Little Shop", "plugin": "Mylittleshop.esp", "package": "0x0333E5", "from": 8, "to": 18,
	//     "replaces": "0x0333DD", "factions": ["0x...."] }
	// or from Papyrus: HB_Core.RegisterWorkplace(name, package, from, to, replacesActor)
	namespace
	{
		std::vector<Workplace> g_work;
		std::uint32_t Fnv(const std::string& s) { std::uint32_t h = 2166136261u; for (unsigned char c : s) { h ^= c; h *= 16777619u; } return h ? h : 1; }
		RE::FormID Resolve(const std::string& plugin, const J* v)
		{
			if (!v || v->s.empty()) return 0;
			const auto local = static_cast<RE::FormID>(std::stoul(v->s, nullptr, 16) & 0xFFFFFF);
			auto dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupFormID(local, plugin) : 0;
		}
	}

	void AddWorkplace(Workplace w)
	{
		w.hash = Fnv(w.name);
		for (auto& x : g_work) if (x.hash == w.hash) { x = w; return; }
		spdlog::info("workplace '{}': package {:08X}, {}-{} h, replaces {:08X}, {} factions", w.name, w.package, w.from, w.to, w.replaces, w.factions.size());
		g_work.push_back(std::move(w));
	}

	void LoadWorkplaces()
	{
		const std::filesystem::path dir = "Data/SKSE/Plugins/Herzensband/Workplaces";
		std::error_code ec;
		if (!std::filesystem::exists(dir, ec)) return;
		for (auto& f : std::filesystem::directory_iterator(dir, ec)) {
			if (f.path().extension() != ".json") continue;
			std::ifstream in(f.path(), std::ios::binary);
			std::stringstream ss; ss << in.rdbuf();
			const std::string d = ss.str();
			Parser ps{ d };
			const J root = ps.val();
			const J* name = root.get("name");
			const J* plugin = root.get("plugin");
			if (!name || !plugin) { spdlog::info("workplace file {} has no name/plugin", f.path().filename().string()); continue; }
			Workplace w;
			w.name = name->s;
			w.package = Resolve(plugin->s, root.get("package"));
			w.replaces = Resolve(plugin->s, root.get("replaces"));
			if (auto v = root.get("from")) w.from = std::stof(v->s);
			if (auto v = root.get("to")) w.to = std::stof(v->s);
			if (auto v = root.get("factions"))
				for (auto& fv : v->a) if (auto id = Resolve(plugin->s, &fv)) w.factions.push_back(id);
			if (!w.package || !RE::TESForm::LookupByID<RE::TESPackage>(w.package)) { spdlog::info("workplace '{}': package not found (is {} active?)", w.name, plugin->s); continue; }
			AddWorkplace(std::move(w));
		}
	}

	// ================================================================ (1.2.5) profiles: other mods give their own people a fixed character
	// Data/SKSE/Plugins/Herzensband/Profiles/*.json - one profile, or { "plugin": "...", "profiles": [ ... ] }:
	//   { "plugin": "Bathhouses.esp", "base": "0x000D62", "name": "Ylva",
	//     "personality": "Playful", "likes": "flowers", "dislikes": "weapons", "libido": 55, "orientation": "bi", "poly": false,
	//     "reunion": "...", "confess": "...", "invite": "..." }   (the three lines are optional)
	// personality: Shy Passionate Romantic Playful Proud Devoted Bold Infatuated Commanding Domineering Clingy Fickle Aloof Guilt-tripping
	// likes/dislikes: jewelry flowers food books weapons clothing potions; orientation: straight, bi, gay
	namespace
	{
		struct DropProfile { std::string name, reunion, confess, invite; SpecialProfile p{}; };
		std::deque<DropProfile> g_drop;   // deque: the pointers in p stay valid
		int CatByName(const J* v, int def)
		{
			if (!v) return def;
			const std::string s = Lower(v->s);
			if (s.rfind("jewel", 0) == 0) return kCatJewelry;
			if (s.rfind("flower", 0) == 0) return kCatFlowers;
			if (s.rfind("food", 0) == 0) return kCatFood;
			if (s.rfind("book", 0) == 0) return kCatBooks;
			if (s.rfind("weapon", 0) == 0) return kCatWeapons;
			if (s.rfind("cloth", 0) == 0) return kCatClothes;
			if (s.rfind("potion", 0) == 0) return kCatPotions;
			return def;
		}
		int PersByName(const J* v)
		{
			if (!v || v->s.size() < 3) return kRomantic;
			const std::string s = Lower(v->s);
			for (int i = 0; i < kPersCount; ++i) if (Lower(PersName(i)).rfind(s.substr(0, 4), 0) == 0) return i;
			return kRomantic;
		}
		void AddDropProfile(const std::string& plugin, const J& o, const std::string& file)
		{
			const RE::FormID base = Resolve(plugin, o.get("base"));
			if (!base || !RE::TESForm::LookupByID<RE::TESNPC>(base)) { spdlog::info("profile in {}: base not found (is {} active?)", file, plugin); return; }
			for (auto& old : g_drop) if (old.p.base == base) { spdlog::info("profile in {}: {:08X} already has a profile", file, base); return; }
			DropProfile& d = g_drop.emplace_back();
			if (auto x = o.get("name")) d.name = x->s;
			if (auto x = o.get("reunion")) d.reunion = x->s;
			if (auto x = o.get("confess")) d.confess = x->s;
			if (auto x = o.get("invite")) d.invite = x->s;
			d.p.base = base;
			d.p.name = d.name.c_str();
			d.p.pers = PersByName(o.get("personality"));
			d.p.likes = CatByName(o.get("likes"), kCatFlowers);
			d.p.dislikes = CatByName(o.get("dislikes"), kCatWeapons);
			if (d.p.dislikes == d.p.likes) d.p.dislikes = (d.p.likes + 1) % kCatCount;
			d.p.libido = 50;
			if (auto x = o.get("libido")) d.p.libido = std::clamp(std::atoi(x->s.c_str()), 0, 100);
			d.p.orient = 1;
			if (auto x = o.get("orientation")) {
				const auto s = Lower(x->s);
				if (s.rfind("straight", 0) == 0 || s.rfind("hetero", 0) == 0) d.p.orient = 0;
				else if (s.rfind("gay", 0) == 0 || s.rfind("homo", 0) == 0 || s.rfind("lesb", 0) == 0) d.p.orient = 2;
			}
			d.p.poly = false;
			if (auto x = o.get("poly")) d.p.poly = x->s == "true";
			d.p.reunion = d.reunion.empty() ? nullptr : d.reunion.c_str();
			d.p.confess = d.confess.empty() ? nullptr : d.confess.c_str();
			d.p.invite = d.invite.empty() ? nullptr : d.invite.c_str();
			spdlog::info("profile '{}' ({:08X}) from {}: {}, likes {}, dislikes {}, libido {}, orient {}{}", d.name, base, file, PersName(d.p.pers), d.p.likes, d.p.dislikes, d.p.libido, d.p.orient, d.p.invite ? ", invites" : "");
		}
		template <class F>
		void ForJsonFiles(const char* folder, F&& fn)
		{
			const std::filesystem::path dir = std::filesystem::path("Data/SKSE/Plugins/Herzensband") / folder;
			std::error_code ec;
			if (!std::filesystem::exists(dir, ec)) return;
			for (auto& f : std::filesystem::directory_iterator(dir, ec)) {
				if (f.path().extension() != ".json") continue;
				std::ifstream in(f.path(), std::ios::binary);
				std::stringstream ss; ss << in.rdbuf();
				const std::string d = ss.str();
				Parser ps{ d };
				fn(ps.val(), f.path().filename().string());
			}
		}
	}

	void LoadProfiles()
	{
		ForJsonFiles("Profiles", [](const J& root, const std::string& file) {
			const J* pl = root.get("plugin");
			if (auto list = root.get("profiles")) {
				for (auto& o : list->a) {
					const J* p2 = o.get("plugin");
					if (p2 || pl) AddDropProfile((p2 ? p2 : pl)->s, o, file);
				}
			} else if (pl) AddDropProfile(pl->s, root, file);
			else spdlog::info("profile file {} has no plugin", file);
		});
	}

	const SpecialProfile* FindDropProfile(RE::FormID base)
	{
		for (auto& d : g_drop) if (d.p.base == base) return &d.p;
		return nullptr;
	}

	// ================================================================ (1.2.5) date places: other mods offer a room for a date with their people
	// Data/SKSE/Plugins/Herzensband/DateSpots/*.json:
	//   { "plugin": "Bathhouses.esp", "spots": [ { "ref": "0x0012AB", "name": "the Silver Bath", "actors": ["0x000D62"], "chance": 100 } ] }
	// ref: a placed marker where the date takes place; actors: base (or reference) FormIDs of the people who would meet you there
	namespace
	{
		struct DateSpot { RE::FormID ref = 0; std::string name; std::vector<RE::FormID> actors; int chance = 100; };
		std::vector<DateSpot> g_spots;
	}

	void LoadDateSpots()
	{
		ForJsonFiles("DateSpots", [](const J& root, const std::string& file) {
			const J* pl = root.get("plugin");
			const J* list = root.get("spots");
			if (!list) { spdlog::info("date spot file {} has no spots", file); return; }
			for (auto& o : list->a) {
				const J* p2 = o.get("plugin");
				const std::string plugin = p2 ? p2->s : pl ? pl->s : "";
				DateSpot s;
				s.ref = Resolve(plugin, o.get("ref"));
				if (!s.ref || !RE::TESForm::LookupByID<RE::TESObjectREFR>(s.ref)) { spdlog::info("date spot in {}: ref not found (is {} active?)", file, plugin); continue; }
				if (auto x = o.get("name")) s.name = x->s;
				if (auto x = o.get("chance")) s.chance = std::clamp(std::atoi(x->s.c_str()), 0, 100);
				if (auto x = o.get("actors")) for (auto& v : x->a) if (auto id = Resolve(plugin, &v)) s.actors.push_back(id);
				if (s.actors.empty()) { spdlog::info("date spot '{}' in {}: no actors", s.name, file); continue; }
				spdlog::info("date spot '{}' ({:08X}) from {}: {} people, chance {}", s.name, s.ref, file, s.actors.size(), s.chance);
				g_spots.push_back(std::move(s));
			}
		});
	}

	// ================================================================ (1.2.5) outfits: how attractive, fearsome and revealing other mods' pieces are
	// Data/SKSE/Plugins/Herzensband/Outfits/*.json:
	//   { "plugin": "Apachii_DivineEleganceStore.esm",
	//     "default": [2, 0, 0],                       every body piece of the plugin: [attraction -10..10, fear 0..30, reveal 0..10]
	//     "words": { "gown": [7, 0, 0], "corset": [5, 0, 4] },   body pieces by name (part of the name, any case; the first that fits)
	//     "items": { "0x000D62": [9, 0, 2] } }      one piece (FormID in the plugin) - wins over words and default
	// The player's own values (Heartbound > Your outfit) win over all of it.
	void LoadOutfits()
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		if (!dh) return;
		auto look = [](const J* v, const char* why) {
			ItemLook l; l.why = why;
			if (!v || v->a.empty()) return l;
			l.attr = std::clamp(std::atoi(v->a[0].s.c_str()), -10, 10);
			if (v->a.size() > 1) l.fear = std::clamp(std::atoi(v->a[1].s.c_str()), 0, 30);
			if (v->a.size() > 2) l.reveal = std::clamp(std::atoi(v->a[2].s.c_str()), 0, 10);
			return l;
		};
		ForJsonFiles("Outfits", [&](const J& root, const std::string& file) {
			const J* pl = root.get("plugin");
			if (!pl || pl->s.empty()) { spdlog::info("outfit file {} has no plugin", file); return; }
			const auto* mod = dh->LookupModByName(pl->s);
			if (!mod) { spdlog::info("outfit file {}: {} is not active", file, pl->s); return; }
			const J* def = root.get("default");
			const J* words = root.get("words");
			int byDefault = 0, byWord = 0, byItem = 0;
			if (def || words) {
				for (auto o : dh->GetFormArray<RE::TESObjectARMO>()) {
					if (!o || o->GetFile(0) != mod || !o->GetName() || !*o->GetName()) continue;
					if (!o->HasPartOf(RE::BGSBipedObjectForm::BipedObjectSlot::kBody)) continue;   // words and default: body pieces only (gloves, boots, jewelry by FormID)
					std::string n = o->GetName();
					for (auto& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
					bool done = false;
					if (words)
						for (auto& [w, v] : words->o) {
							std::string lw = w;
							for (auto& c : lw) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
							if (!lw.empty() && n.find(lw) != std::string::npos) { SetDropLook(o->GetFormID(), look(&v, "its maker's value")); ++byWord; done = true; break; }
						}
					if (!done && def) { SetDropLook(o->GetFormID(), look(def, "its maker's value")); ++byDefault; }
				}
			}
			if (auto items = root.get("items"))
				for (auto& [id, v] : items->o) {
					J key; key.s = id;
					const RE::FormID fid = Resolve(pl->s, &key);
					auto o = fid ? RE::TESForm::LookupByID<RE::TESObjectARMO>(fid) : nullptr;
					if (!o) { spdlog::info("outfit file {}: {} is no armor in {}", file, id, pl->s); continue; }
					SetDropLook(fid, look(&v, "its maker's value")); ++byItem;
				}
			spdlog::info("outfit file {} ({}): {} pieces by name, {} by default, {} by FormID", file, pl->s, byWord, byDefault, byItem);
		});
	}

	RE::TESObjectREFR* DateSpotFor(RE::Actor* a)
	{
		auto base = a ? a->GetActorBase() : nullptr;
		if (!base) return nullptr;
		std::vector<const DateSpot*> fit;
		for (auto& s : g_spots)
			for (auto id : s.actors)
				if (id == base->GetFormID() || id == a->GetFormID()) { fit.push_back(&s); break; }
		if (fit.empty()) return nullptr;
		const DateSpot* s = fit[static_cast<size_t>(Rand01() * fit.size()) % fit.size()];
		if (Rand01() * 100.0f >= s->chance) return nullptr;
		auto ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(s->ref);
		if (ref) spdlog::info("date spot for {}: '{}'", Name(a), s->name);
		return ref;
	}

	std::string DateSpotName(RE::TESObjectREFR* spot)
	{
		if (!spot) return {};
		for (auto& s : g_spots) if (s.ref == spot->GetFormID()) return GameStr(s.name.c_str());
		return {};
	}


	const Workplace* FindWorkplace(std::uint32_t hash)
	{
		for (auto& w : g_work) if (w.hash == hash) return &w;
		return nullptr;
	}
	const std::vector<Workplace>& Workplaces() { return g_work; }

	// ================================================================ voice packs: more voices can be added later, as files only
	// Data/SKSE/Plugins/Herzensband/Voices/*.json, recordings in Data/Sound/Voice/Heartbound/<folder>/<line hash>.wav:
	//   { "name": "Heartbound - Male Voices", "folder": "maleeventoned", "sex": "male",
	//     "personalities": ["Bold", "Proud"],                        (optional: for people whose voice type no pack lists)
	//     "voiceTypes": [ { "plugin": "Skyrim.esm", "id": "0x013AD3" } ] }
	namespace
	{
		struct VoicePack { std::string name, folder; int sex = -1; std::vector<std::string> pers; std::vector<RE::FormID> types; };
		std::vector<VoicePack> g_voices;
		std::string LowS(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
	}

	void LoadVoicePacks()
	{
		const std::filesystem::path dir = "Data/SKSE/Plugins/Herzensband/Voices";
		std::error_code ec;
		if (!std::filesystem::exists(dir, ec)) return;
		for (auto& f : std::filesystem::directory_iterator(dir, ec)) {
			if (f.path().extension() != ".json") continue;
			std::ifstream in(f.path(), std::ios::binary);
			std::stringstream ss; ss << in.rdbuf();
			const std::string d = ss.str();
			Parser ps{ d };
			const J root = ps.val();
			VoicePack v;
			if (auto x = root.get("name")) v.name = x->s;
			if (auto x = root.get("folder")) v.folder = LowS(x->s);
			if (v.folder.empty()) { spdlog::info("voice pack {}: no folder", f.path().filename().string()); continue; }
			if (!std::filesystem::exists(std::filesystem::path("Data/Sound/Voice/Heartbound") / v.folder, ec)) {
				spdlog::info("voice pack '{}': folder Sound/Voice/Heartbound/{} missing - skipped", v.name, v.folder); continue;
			}
			if (auto x = root.get("sex")) { const auto s = LowS(x->s); v.sex = s == "female" ? 1 : s == "male" ? 0 : -1; }
			if (auto x = root.get("personalities")) for (auto& p : x->a) v.pers.push_back(LowS(p.s));
			if (auto x = root.get("voiceTypes"))
				for (auto& t : x->a) {
					const J* pl = t.get("plugin");
					if (auto id = pl ? Resolve(pl->s, t.get("id")) : 0) v.types.push_back(id);
				}
			spdlog::info("voice pack '{}': folder {}, sex {}, {} voice types, {} personalities", v.name, v.folder, v.sex, v.types.size(), v.pers.size());
			g_voices.push_back(std::move(v));
		}
	}

	const char* VoicePackByType(RE::FormID voiceType)
	{
		for (auto& v : g_voices)
			for (auto t : v.types) if (t == voiceType) return v.folder.c_str();
		return nullptr;
	}

	const char* VoicePackFallback(bool female, int pers)
	{
		const std::string p = LowS(PersName(pers));
		const VoicePack* any = nullptr;
		for (auto& v : g_voices) {
			if (v.sex != -1 && v.sex != (female ? 1 : 0)) continue;
			if (std::ranges::find(v.pers, p) != v.pers.end()) return v.folder.c_str();
			if (v.pers.empty() && !any) any = &v;
		}
		if (pers == kCommanding || pers == kDomineering) return VoicePackFallback(female, kProud);   // (1.1) packs made for 1.0 know no "commanding": the proud voice fits
		return any ? any->folder.c_str() : nullptr;
	}
	std::uint32_t VoiceHash(const char* folder)
	{
		std::uint32_t h = 0x811C9DC5u;
		for (const char* c = folder; c && *c; ++c) h = (h ^ static_cast<unsigned char>(*c)) * 0x01000193u;
		return h;
	}

	// (1.3) Nexus wish: pick the voice per person (a priestess who sounds like a Nord, not like the voice her type maps to).
	// Heartbound's own three voices plus every installed voice pack for this sex - only folders that are really there
	std::vector<VoiceChoice> VoiceChoices(bool female)
	{
		std::vector<VoiceChoice> out;
		std::error_code ec;
		auto have = [&](const char* f) { return std::filesystem::exists(std::filesystem::path("Data/Sound/Voice/Heartbound") / f, ec); };
		if (female)
			for (auto [f, n] : { std::pair{ "femaleeventoned", "Even-toned" }, std::pair{ "femalesultry", "Sultry" }, std::pair{ "femaleyoungeager", "Young and eager" } })
				if (have(f)) out.push_back({ f, Tr(n) });
		for (auto& v : g_voices) {
			if (v.sex != -1 && v.sex != (female ? 1 : 0)) continue;
			if (std::ranges::any_of(out, [&](const VoiceChoice& c) { return v.folder == c.folder; })) continue;
			std::string n = v.name.empty() ? v.folder : v.name;
			for (const char* cut : { "Heartbound - ", "Female ", "Male " })
				if (n.starts_with(cut)) n = n.substr(std::strlen(cut));
			out.push_back({ v.folder.c_str(), n });
		}
		return out;
	}

	bool WorkHours(const Workplace& w, float hour)
	{
		return w.from <= w.to ? (hour >= w.from && hour < w.to) : (hour >= w.from || hour < w.to);
	}
}
