// Heartbound - the player's own scene choice: every OStim scene file is read once, sorted into categories
// (kiss, hug, hold close, hold hands, carry, dance, cuddle). Ticked scenes are played; none ticked = automatic choice.
#include "HB.h"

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
					}
				} else if (c == '[') {
					v.t = J::kArr; ++i;
					for (;;) {
						ws();
						if (i >= d.size()) break;
						if (d[i] == ']') { ++i; break; }
						if (d[i] == ',') { ++i; continue; }
						v.a.push_back(val(depth + 1));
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
			std::ifstream f(it->path(), std::ios::binary);
			std::string data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
			Parser p{ data };
			const J root = p.val();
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
	bool WorkHours(const Workplace& w, float hour)
	{
		return w.from <= w.to ? (hour >= w.from && hour < w.to) : (hour >= w.from || hour < w.to);
	}
}
