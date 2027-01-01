// Herzensband - relationship model, rules, texts
#include "HB.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <cstring>
#include <unordered_map>
#include <fstream>
#include <random>
#include <sstream>

namespace HB
{
	Rendezvous g_rdv;
	bool g_imported = false;

	namespace
	{
		std::recursive_mutex g_lock;
		std::unordered_map<RE::FormID, Rel> g_rels;
		std::map<std::string, int, std::less<>> g_cfg;
		std::mt19937 g_rng{ std::random_device{}() };

		float Clamp(float v, float lo = 0.0f, float hi = 100.0f) { return std::clamp(v, lo, hi); }
		int ClampI(float v, int lo = 1, int hi = 97) { return std::clamp(static_cast<int>(std::lround(v)), lo, hi); }

		std::uint64_t Mix(std::uint64_t x)
		{
			x += 0x9E3779B97F4A7C15ull;
			x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
			x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
			return x ^ (x >> 31);
		}

		RE::PlayerCharacter* P() { return RE::PlayerCharacter::GetSingleton(); }

		float DiffMod() { return Cfg("difficulty") == 0 ? 12.0f : (Cfg("difficulty") == 2 ? -12.0f : 0.0f); }
		float GainMul() { return Cfg("difficulty") == 0 ? 1.4f : (Cfg("difficulty") == 2 ? 0.7f : 1.0f); }

		void Add(float& v, float d) { v = Clamp(v + d); }
		void Gain(float& v, float d) { v = Clamp(v + (d > 0 ? d * GainMul() : d)); }

		bool HasKw(RE::TESForm* f, std::string_view kw)
		{
			auto k = f ? f->As<RE::BGSKeywordForm>() : nullptr;
			return k && k->HasKeywordString(kw);
		}

		const char* kPersNames[] = { "Shy", "Passionate", "Romantic", "Playful", "Proud", "Devoted", "Bold", "Infatuated", "Commanding", "Domineering", "Clingy", "Fickle", "Aloof", "Guilt-tripping" };
		const char* kCatNames[] = { "Jewelry & gems", "Flowers & herbs", "Food & drink", "Books", "Weapons & armor", "Clothing", "Potions" };
	}

	std::recursive_mutex& Lock() { return g_lock; }

	float Rand01() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(g_rng); }
	std::string Pick(const std::vector<const char*>& pool)
	{
		if (pool.empty()) return {};
		return pool[std::uniform_int_distribution<size_t>(0, pool.size() - 1)(g_rng)];
	}

	double Now()
	{
		auto c = RE::Calendar::GetSingleton();
		return c ? static_cast<double>(c->GetCurrentGameTime()) : 0.0;
	}
	float Hour()
	{
		auto c = RE::Calendar::GetSingleton();
		return c ? c->GetHour() : 12.0f;
	}
	int Today() { return static_cast<int>(std::floor(Now())); }

	// ================================================================== settings
	const std::vector<SettingDef>& SettingDefs()
	{
		static const std::vector<SettingDef> defs = {
			// General & controls
			{ "hotkey", "Controls", "Key (keyboard)", "Opens Heartbound. Looking at someone opens their page, otherwise the main menu.", 1, 0, 11, 1,
				{ "Off", "H", "J", "K", "L", "N", "B", "G", "U", "O", "P", "F7" } },
			{ "padButton", "Controls", "Button (controller)", "Hold to open Heartbound. A short press still goes to the game.", 1, 0, 5, 1,
				{ "Off", "Hold D-pad down", "Hold D-pad up", "Press & hold left stick", "Press & hold right stick", "Hold Back button" } },
			{ "keyCode", "MCM", "Key (any)", "Set in the Mod Configuration Menu.", 0, 0, 281, 1, {} },
			{ "padCode", "MCM", "Controller button (any)", "Set in the Mod Configuration Menu.", 0, 0, 281, 1, {} },
			{ "padHold", "Controls", "Hold time", "How long the controller button must be held.", 6, 3, 15, 1, {}, "/ s" },
			// (1.2.6) Nexus: "give us the option to rebind it; the hold E thing is not working well"
			{ "holdActivate", "Controls", "Hold E for the quick dialogue", "Holding Activate (E / A) on someone opens Heartbound's quick dialogue. Off: E stays Skyrim's own - use the quick dialogue key from the Mod Configuration Menu instead.", 1, 0, 1, 1, {} },
			{ "talkCode", "MCM", "Quick dialogue key (any)", "Set in the Mod Configuration Menu.", 0, 0, 281, 1, {} },
			{ "difficulty", "Controls", "Difficulty", "How easily hearts are won.", 1, 0, 2, 1, { "Easy", "Normal", "Hard" } },
			{ "showChances", "Controls", "Show success chances", "Shows the estimated chance in percent in the menu.", 1, 0, 1, 1, {} },
			{ "sexAuto", "Display", "Intimate scenes run by themselves", "OStim's automatic mode picks positions and pace. Off: you choose yourself. By nature and mood: your partner decides - passionate, bold and commanding people take over often, shy and aloof ones leave it to you, and nobody wants to lead when hurt, jealous or unhappy.", 1, 0, 2, 1, { "Off", "On", "By nature and mood" }, "" },
			{ "promptTimeout", "Controls", "Time to answer requests", "After this, a request counts as “Not now”. 0 = waits until you answer.", 30, 0, 90, 5, {}, " s" },
			// Attraction
			{ "interest", "Attraction", "Who may take an interest in you", "Applies to flirts, admirers and relationships.", 0, 0, 4, 1,
				{ "Everyone", "Women only", "Men only", "Opposite sex only", "Same sex only" } },
			{ "npcOrient", "Attraction", "NPCs have their own orientation", "On: each person is straight, bi or gay. Off: everyone is open.", 1, 0, 1, 1, {} },
			{ "sameSexOpen", "Attraction", "Open to the same sex", "Share of people (with their own orientation) who can fall for their own sex.", 50, 0, 100, 10, {}, " %" },
			{ "minStageKiss", "Attraction", "Kissing from", "The stage at which kisses become possible.", 3, 1, 4, 1, { "Acquaintance", "Friend", "Smitten", "Partner" } },
			{ "minStageSex", "Attraction", "Intimacy from", "The stage at which intimacy becomes possible. Strong desire can skip this for affairs.", 3, 2, 6, 1,
				{ "Friend", "Smitten", "Partner", "Engaged", "Married" } },
			{ "ffRole", "Attraction", "Woman & woman: leading role", "Who takes the lead. By default bold, proud, playful, passionate and commanding women lead (strap-on per OStim settings). Commanding people lead with a man too; each person's page can override it.", 0, 0, 2, 1,
				{ "Her nature decides", "She leads", "You lead" } },
			// Initiative
			{ "paused", "Initiative", "Pause Heartbound", "On: nobody approaches you, comments or starts anything - for long quest conversations. Your menu still works. Switch it off again afterwards.", 0, 0, 1, 1, {} },
			{ "initiative", "Initiative", "Partners show affection on their own", "Hugs, kisses, gifts and more – without you asking.", 1, 0, 1, 1, {} },
			{ "initMode", "Initiative", "Tender moments", "Whether you are asked first.", 0, 0, 2, 1,
				{ "Always ask", "Hugs & kisses automatic", "Everything automatic" } },
			{ "initFreq", "Initiative", "Frequency", "How often someone approaches you.", 2, 1, 4, 1, { "Rarely", "Normal", "Often", "Very often" } },
			{ "initMinStage", "Initiative", "Initiative from", "The stage at which people take the initiative.", 3, 2, 4, 1, { "Friend", "Smitten", "Partner" } },
			{ "initSex", "Initiative", "Suggest intimacy too", "Partners may try to seduce you.", 1, 0, 1, 1, {} },
			{ "banter", "Initiative", "Banter", "Partners talk to you on their own now and then - on the road, at home, in town, after a fight. Two of your partners close together talk to each other too.", 2, 0, 3, 1,
				{ "Off", "Rarely", "Normal", "Often" } },
			{ "initGifts", "Initiative", "Gifts from partners", "Partners sometimes surprise you with little presents.", 1, 0, 1, 1, {} },
			{ "blockMounted", "Initiative", "Not on horseback", "No advances while you are riding.", 1, 0, 1, 1, {} },
			{ "blockWeapon", "Initiative", "Not with weapons drawn", "No advances while a weapon or magic is drawn.", 1, 0, 1, 1, {} },
			{ "blockSneak", "Initiative", "Not while sneaking", "No advances while you are sneaking.", 1, 0, 1, 1, {} },
			// Admirers
			{ "admirers", "Admirers", "Admirers", "Strangers who find you attractive cast glances your way or speak to you.", 2, 0, 3, 1,
				{ "Off", "Rarely", "Normal", "Often" } },
			{ "affairs", "Admirers", "Secret trysts", "People may invite you to meet at night – behind the houses or at their home.", 1, 0, 1, 1, {} },
			{ "admirerMin", "Admirers", "Minimum attraction", "How strongly someone must be drawn to you before they make a move.", 45, 30, 90, 5, {}, "" },
			// Jealousy
			{ "aboutUs", "Display", "\"About us...\" in conversations", "Who gets Heartbound's \"About us...\" line in Skyrim's own dialogue.", 0, 0, 3, 1,
				{ "Everyone", "Women only", "Friends and up", "Off" } },
			{ "awww", "Display", "Awwww - Interactive Touch", "With Awwww installed: your partners are lovers there, friends are friends, touches there count here, and someone hurt or jealous says no.", 1, 0, 1, 1, {} },
			{ "oslAroused", "Display", "OSL / SLO Aroused", "With OSL Aroused or SLO Aroused NG installed: arousal colours what your people want right now. With OSL Aroused a flirt or a disappointment also moves it a little.", 1, 0, 1, 1, {} },
			{ "afterglow", "Display", "OStim Afterglow", "With OStim Afterglow installed: devoted partners seek you out more, Heartbound waits while Afterglow speaks, and Heartbound's milestones count there too.", 1, 0, 1, 1, {} },
			{ "realmforge", "Display", "Realmforge", "With Realmforge installed: your partner is your consort at court and cares about your deeds as a ruler.", 1, 0, 1, 1, {} },
			{ "skyrimnet", "Display", "SkyrimNet", "With SkyrimNet installed: its AI knows how each person feels about you, and Heartbound's milestones become their memories.", 1, 0, 1, 1, {} },
			{ "skyrimnetActions", "Display", "SkyrimNet: actions", "SkyrimNet's AI may let someone ask you for a kiss, a hug or a date - through Heartbound's own question, so you still decide.", 1, 0, 1, 1, {} },
			{ "menuPause", "Display", "The menu pauses the game", "On: the world stops while the Heartbound menu (H) is open. Off: it keeps running (as with Skyrim Souls RE) - the person you opened it on stands still and waits for you.", 1, 0, 1, 1, {} },
			{ "stress", "Display", "Stress and Fear", "With Stress and Fear installed: love eases your stress - a no, a breakup or a loss raises it.", 1, 0, 1, 1, {} },
			{ "stressScenes", "Display", "Stress and Fear: intimate scenes", "Whether intimate scenes ease your stress. Auto: only if no other mod (OStress, OStim On Demand Stress Relief) does it already.", 0, 0, 2, 1, { "Auto", "Always", "Never" } },
			{ "aftercare", "Display", "Post-Scene Aftercare", "With Post-Scene Aftercare installed: your partner waits for the bath and the bed and bathes along with you.", 1, 0, 1, 1, {} },
			{ "jealousy", "Jealousy", "Jealousy", "Partners react when they see you with others.", 1, 0, 1, 1, {} },
			{ "polyMode", "Jealousy", "Multiple partners", "How partners feel about there being others.", 1, 0, 2, 1,
				{ "No one accepts it", "Depends on personality", "Everyone accepts it" } },
			{ "jealStrength", "Jealousy", "Strength", "How fiercely jealousy strikes.", 1, 0, 2, 1, { "Mild", "Normal", "Strong" } },
			{ "breakups", "Jealousy", "Breakups possible", "When deeply hurt, someone may end the relationship.", 1, 0, 1, 1, {} },
			{ "maxPartners", "Jealousy", "Maximum partners", "0 = unlimited.", 0, 0, 10, 1, {}, "" },
			{ "maxBest", "Friends", "Maximum best friends", "How many best friends you can have. 0 = unlimited.", 1, 0, 10, 1, {}, "" },
			// Bed
			{ "bed", "Bed & Sleep", "Partners join you in bed", "When you lie in bed (e.g. with Go To Bed), a partner may join you.", 1, 0, 1, 1, {} },
			{ "bedDoubleOnly", "Bed & Sleep", "Double beds only", "No one joins you in a single bed.", 0, 0, 1, 1, {} },
			{ "bedMinStage", "Bed & Sleep", "Into bed from", "The stage at which someone joins you in bed.", 4, 3, 4, 1, { "Smitten", "Partner" } },
			{ "sleepAfter", "Bed & Sleep", "After a bed scene", "Who takes care of falling asleep together.", 0, 0, 2, 1,
				{ "Automatic (Aftercare, if installed)", "Heartbound asks", "Nothing" } },
			// Drinking
			{ "drunk", "Drinking", "Drinking & drunkenness", "Heartbound's own alcohol: drunk stages, swaying, blurred sight, throwing up - for you and everyone. Off: drinks are only food again (for another drunk mod).", 1, 0, 1, 1, {} },
			// Display
			{ "toasts", "Display", "Show notifications", "Short messages at the top of the screen.", 1, 0, 1, 1, {} },
			// (1.4) Nexus: the notes and thoughts covered Skyrim's compass at the top - they can move
			{ "toastPos", "Display", "Position of notifications", "Where notifications and people's thoughts appear on the screen. Move them if they cover your compass or another HUD element.", 0, 0, 4, 1,
				{ "Top", "Below the compass", "Left side", "Right side", "Bottom" } },
			{ "quotes", "Display", "Show NPC lines", "What people say to you appears as a quote.", 1, 0, 1, 1, {} },
			{ "voice", "Display", "Spoken lines", "People say their lines out loud. Heartbound's own voices (made with ElevenLabs) - similar to Skyrim's, but not the original actors.", 1, 0, 1, 1, {} },
			{ "expressions", "Display", "Facial expressions", "Smiles, blushes, jealousy (MfgFix NG).", 1, 0, 1, 1, {} },
			{ "dialogueCam", "Display", "Dialogue camera", "Hold Activate on someone: you turn to each other and the camera moves in close, like a Skyrim conversation.", 1, 0, 1, 1, {} },
			{ "emotes", "Display", "Hearts over heads", "A heart, broken heart or little cloud above someone when they react to you.", 1, 0, 1, 1, {} },
			{ "guide", "Display", "Guide to dates", "Shows direction and distance to the agreed meeting place.", 1, 0, 1, 1, {} },
			{ "camDefault", "Display", "Camera in scenes", "Free camera by default; the Heartbound key switches to first person (POV) during a scene.", 1, 0, 2, 1,
				{ "OStim's camera", "Free camera", "First person (POV)" } },
		};
		return defs;
	}

	static const SettingDef* Def(std::string_view key)
	{
		for (auto& d : SettingDefs())
			if (key == d.key) return &d;
		return nullptr;
	}

	// the hotkey choice is stored as its index; map index -> DirectInput code
	int HotkeyCode(int idx)
	{
		static const int codes[] = { 0, 35, 36, 37, 38, 49, 48, 34, 22, 24, 25, 65 };
		return idx >= 0 && idx < 12 ? codes[idx] : 0;
	}

	int Cfg(std::string_view key)
	{
		std::scoped_lock l(g_lock);
		if (auto it = g_cfg.find(key); it != g_cfg.end()) return it->second;
		if (auto d = Def(key)) return d->def;
		// Papyrus hands keys over in any case ("camdefault"): match without case
		for (auto& [k, v] : g_cfg)
			if (_stricmp(k.c_str(), std::string(key).c_str()) == 0) return v;
		for (auto& d : SettingDefs())
			if (_stricmp(d.key, std::string(key).c_str()) == 0) return d.def;
		return 0;
	}

	static std::filesystem::path CfgPath()
	{
		wchar_t exe[MAX_PATH]{};
		GetModuleFileNameW(nullptr, exe, MAX_PATH);
		return std::filesystem::path(exe).parent_path() / "Data" / "SKSE" / "Plugins" / "Herzensband" / "Herzensband.ini";
	}

	void SetCfg(std::string_view key, int value)
	{
		std::scoped_lock l(g_lock);
		if (auto d = Def(key)) value = std::clamp(value, d->min, d->max);
		g_cfg[std::string(key)] = value;
		SaveSettings();
	}

	void LoadSettings()
	{
		std::scoped_lock l(g_lock);
		for (auto& d : SettingDefs()) g_cfg[d.key] = d.def;
		std::ifstream f(CfgPath());
		std::string line;
		bool camV2 = false;
		while (std::getline(f, line)) {
			if (line.starts_with("camV2=")) camV2 = true;
			auto p = line.find('=');
			if (p == std::string::npos || line[0] == ';' || line[0] == '[') continue;
			auto k = line.substr(0, p);
			try {
				int v = std::stoi(line.substr(p + 1));
				if (k == "promptTimeout" && v == 12) v = 30;   // the old default was too short to read
				if (auto d = Def(k)) g_cfg[k] = std::clamp(v, d->min, d->max);
			} catch (...) {}
		}
		if (!camV2) g_cfg["camDefault"] = 1;   // once: Heartbound now runs its own free camera
	}

	void SaveSettings()
	{
		std::scoped_lock l(g_lock);
		std::error_code ec;
		std::filesystem::create_directories(CfgPath().parent_path(), ec);
		std::ofstream f(CfgPath(), std::ios::trunc);
		f << "; Herzensband (Heartbound) - settings (can be changed in game via the Heartbound menu)\n[Herzensband]\n";
		for (auto& d : SettingDefs()) f << d.key << '=' << Cfg(d.key) << '\n';
		f << "camV2=1\n";
	}

	// ================================================================== people
	bool IsFemale(RE::Actor* a)
	{
		auto b = a ? a->GetActorBase() : nullptr;
		return b && b->GetSex() == RE::SEX::kFemale;
	}

	std::string GameStr(const char* s)
	{
		if (!s || !*s) return {};
		const int n = static_cast<int>(std::strlen(s));
		if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, n, nullptr, 0) > 0) return s;   // already UTF-8
		const int wn = MultiByteToWideChar(1252, 0, s, n, nullptr, 0);
		std::wstring w(static_cast<size_t>(wn), L'\0');
		MultiByteToWideChar(1252, 0, s, n, w.data(), wn);
		const int un = WideCharToMultiByte(CP_UTF8, 0, w.data(), wn, nullptr, 0, nullptr, nullptr);
		std::string u(static_cast<size_t>(un), '\0');
		WideCharToMultiByte(CP_UTF8, 0, w.data(), wn, u.data(), un, nullptr, nullptr);
		return u;
	}

	std::string Name(RE::Actor* a)
	{
		if (!a) return "?";
		auto n = GameStr(a->GetDisplayFullName());
		// name-hiding mods (NPCs Names Distributor) show "Female Nord" until introduced -
		// once you know someone, Heartbound uses the real name
		if (auto base = a->GetActorBase()) {
			auto real = GameStr(base->GetFullName());
			if (!real.empty() && real != n) {
				Rel* r = FindRel(a->GetFormID());
				if (n.empty() || (r && (r->aff >= 10 || r->stage >= kAcquaint))) return real;
			}
		}
		return n.empty() ? "Someone" : n;
	}

	bool IsRomanceable(RE::Actor* a)
	{
		if (!a || a->IsPlayerRef() || a->IsDead() || a->IsDisabled()) return false;
		auto race = a->GetRace();
		if (!race || race->IsChildRace() || !race->HasKeywordString("ActorTypeNPC")) return false;
		if (a->IsSummoned() || a->IsCommandedActor()) return false;
		return true;
	}

	namespace
	{
		// (1.1) people you already knew in a 1.0 save keep the personality they had then (a leaf lock: nothing is locked inside)
		std::mutex g_legacyLock;
		std::unordered_set<RE::FormID> g_legacy;
		bool Legacy(RE::FormID id) { std::scoped_lock l(g_legacyLock); return g_legacy.contains(id); }
	}

	namespace { std::atomic<bool> g_off{ false }; }
	bool HBOff() { return g_off; }
	void HBSetOff(bool off)
	{
		g_off = off;
		if (!off) { spdlog::info("uninstall: Heartbound switched back on"); return; }
		std::scoped_lock l(g_lock);
		g_rdv = {};   // no date waiting anywhere
		for (auto& [id, r] : g_rels) {   // nobody lives with you or follows you any more: they go back to their own lives
			r.lifeState = 0; r.homeSetup = 0; r.resSlot = -1; r.homeCell = 0;
			r.reunionPending = false; r.confrontPending = false; r.neglected = false;
		}
		spdlog::info("uninstall: Heartbound prepared for removal ({} people released)", g_rels.size());
	}
	std::vector<RE::Actor*> KnownActors()
	{
		std::scoped_lock l(g_lock);
		std::vector<RE::Actor*> v;
		for (auto& [id, r] : g_rels) if (auto a = RE::TESForm::LookupByID<RE::Actor>(id)) v.push_back(a);
		return v;
	}

	Traits GetTraits(RE::Actor* a)
	{
		Traits t;
		if (!a) return t;
		const std::uint64_t s = Mix(static_cast<std::uint64_t>(a->GetFormID()) * 2654435761ull + 77);
		t.pers = static_cast<int>(s % kPersRandom);
		const bool legacy = Legacy(a->GetFormID());
		// (1.1) a third of the proud and the bold do not wait to be asked: they take the lead
		if (legacy) {}
		else if ((t.pers == kProud || t.pers == kBold) && (s >> 56) % 3 == 0) t.pers = kCommanding;
		// (1.1) and some of the proud expect the world at their feet
		else if (t.pers == kProud && (s >> 56) % 3 == 1) t.pers = kDomineering;
		// (1.1) and some of the devoted and the infatuated need to hear it, again and again
		else if ((t.pers == kDevoted && (s >> 56) % 3 == 0) || (t.pers == kInfatuated && (s >> 56) % 3 == 1)) t.pers = kClingy;
		// (1.1) some of the playful never stay long; some of the shy and the proud keep their distance; some romantics and devoted ones make you feel guilty
		else if (t.pers == kPlayful && (s >> 56) % 3 == 0) t.pers = kFickle;
		else if ((t.pers == kShy && (s >> 56) % 3 == 0) || (t.pers == kProud && (s >> 56) % 3 == 2)) t.pers = kAloof;
		else if ((t.pers == kRomantic && (s >> 56) % 3 == 0) || (t.pers == kDevoted && (s >> 56) % 3 == 1)) t.pers = kGuilt;
		t.likes = static_cast<int>((s >> 8) % kCatCount);
		t.dislikes = static_cast<int>((t.likes + 1 + (s >> 16) % (kCatCount - 1)) % kCatCount);
		t.libido = 15 + static_cast<int>((s >> 24) % 81);
		t.taste = static_cast<int>((s >> 32) % 31) - 15;
		if (Cfg("npcOrient")) {
			const int r = static_cast<int>((s >> 40) % 100);
			const int open = Cfg("sameSexOpen");             // % of people open to their own sex
			const int gay = open * 3 / 10;
			t.orient = r < 100 - open ? 0 : (r < 100 - gay ? 1 : 2);
		} else {
			t.orient = 1;
		}
		const int polyChance = (t.pers == kPassionate || t.pers == kPlayful || t.pers == kFickle) ? 45 : (t.pers == kDevoted || t.pers == kDomineering || t.pers == kAloof ? 0 : 22);
		t.poly = static_cast<int>((s >> 48) % 100) < polyChance;
		if (t.pers == kPassionate) t.libido = std::min(100, t.libido + 15);
		if (t.pers == kShy) t.libido = std::max(5, t.libido - 10);
		if (auto sp = FindSpecial(a)) {
			t.pers = sp->pers; t.likes = sp->likes; t.dislikes = sp->dislikes; t.libido = sp->libido; t.poly = sp->poly;
			if (Cfg("npcOrient")) t.orient = sp->orient;
		}
		return t;
	}

	Rel* FindRel(RE::FormID id)
	{
		std::scoped_lock l(g_lock);
		auto it = g_rels.find(id);
		return it == g_rels.end() ? nullptr : &it->second;
	}

	std::vector<std::pair<RE::FormID, Rel*>> AllRels()
	{
		std::scoped_lock l(g_lock);
		std::vector<std::pair<RE::FormID, Rel*>> v;
		for (auto& [id, r] : g_rels) v.emplace_back(id, &r);
		return v;
	}

	static bool InFaction(RE::Actor* a, RE::FormID fid)
	{
		auto f = RE::TESForm::LookupByID<RE::TESFaction>(fid);
		return a && f && a->IsInFaction(f);
	}

	// Amorous Adventures and OStim On Demand (optional, no requirement): they put the people you became lovers with into
	// their own lover factions. Heartbound takes them over once as your partner. Read from the plugin by its local form IDs; if Amorous
	// Adventures is not installed the lookups find nothing and this does nothing.
	namespace { const std::vector<RE::TESFaction*>& LoverFactions(); }

	bool AmorousLover(RE::Actor* a)
	{
		if (!a) return false;
		for (auto f : LoverFactions())
			if (a->IsInFaction(f)) return true;
		return false;
	}

	namespace {
	const std::vector<RE::TESFaction*>& LoverFactions()
	{
		static const std::vector<RE::TESFaction*> facs = [] {
			std::vector<RE::TESFaction*> v;
			auto dh = RE::TESDataHandler::GetSingleton();
			if (!dh) return v;
			for (const char* file : { "SexLab-AmorousAdventures.esp", "AmorousAdventures.esp", "OStim-AmorousAdventures.esp" }) {
				for (RE::FormID local : { 0x011AECu, 0x4BF1F3u }) {   // AmorAdvLoverFaction, AmorAdvUniqueLoverFaction
					if (auto f = dh->LookupForm<RE::TESFaction>(local, file)) v.push_back(f);
				}
				if (!v.empty()) { spdlog::info("amorous adventures: {} lover factions from {}", v.size(), file); break; }
			}
			if (auto f = dh->LookupForm<RE::TESFaction>(0xDAFBE1, "OOD.esp")) {   // OStim On Demand: OODLoverFaction
				v.push_back(f);
				spdlog::info("ostim on demand: lover faction found");
			}
			return v;
		}();
		return facs;
	}
	}

	// (1.3) user: "forget everything" has to work in the other mods too, or they no longer agree. So {he} leaves their lover
	// factions (Amorous Adventures, OStim On Demand) and - as On Demand's own reset does - joins its "second chance".
	// Skyrim's relationship rank follows Heartbound's stage by itself (back to 0). Become lovers there again later and
	// Heartbound takes it over as before (aaImported 2 = forgotten: cleared once {he} is out of the lover factions).
	namespace {
	bool LeaveLoverFactions(RE::Actor* a)
	{
		bool was = false;
		for (auto f : LoverFactions())
			if (a->IsInFaction(f)) { a->AddToFaction(f, -1); was = true; }   // -1 = not a member
		if (was)
			if (auto dh = RE::TESDataHandler::GetSingleton())
				if (auto second = dh->LookupForm<RE::TESFaction>(0x8F54A3, "OOD.esp")) a->AddToFaction(second, 0);   // OODSecondChance
		return was;
	}
	}

	void AmorousForget(RE::Actor* a, Rel& r)
	{
		if (!a) return;
		const bool was = LeaveLoverFactions(a);
		r.aaImported = 2;
		spdlog::info("forget: {} - {}", Name(a), was ? "out of the lover factions of Amorous Adventures / OStim On Demand" : "no lover there");
	}

	// (1.3.1) user: "such edge cases - check whether they exist with the other mods too". After "forget everything" On Demand
	// made a former partner its lover again (Skyrim's rank stayed 4). The same was true for every breakup that did not go
	// through a broken heart - when {he} breaks up with you (jealous, insulted, the Domineering "we're done"): rank 4 stayed,
	// {he} stayed in Amorous Adventures' / On Demand's lover factions, and Heartbound took {him} back as partner from there.
	// Now the per-second pass notices every end of a partnership, whatever caused it, and calls this once: out of those
	// lover factions, never taken over from them again by itself (as after a broken heart), and the pass lowers Skyrim's rank from lover.
	// Skyrim's own marriage is taken over once only (Rel::wedSeen).
	void EndedHere(RE::Actor* a, Rel& r)
	{
		if (!a) return;
		const bool was = LeaveLoverFactions(a);
		r.aaImported = 1;
		spdlog::info("breakup: {} - no longer partners: {}, Skyrim's relationship rank goes down from lover", Name(a),
			was ? "out of the lover factions of Amorous Adventures / OStim On Demand" : "no lover there in other mods");
	}

	void ForgetEverything(RE::Actor* a)
	{
		if (!a) return;
		Rel& r = GetRel(a);
		const auto voice = r.voicePick;   // (1.3) the voice you picked is not part of the relationship - it stays
		const auto awwwRank = r.awwwRank; // (1.3) what Heartbound set in Awww's faction - so it is taken back now, not left at "lover"
		const auto wed = r.wedSeen;       // (1.3.1) Skyrim's marriage was taken over already - not again a second later
		r = Rel{};
		r.voicePick = voice;
		r.awwwRank = awwwRank;
		r.wedSeen = wed;
		// (1.3) user report: after "forget everything" OStim On Demand / Amorous Adventures still listed {him} as your lover,
		// and Heartbound took {him} over again a second later. Now those mods forget too
		AmorousForget(a, r);
		AI::ForgetRank(a);   // (1.3.1) or On Demand makes {him} its lover again at the next scene (rank still 4)
		r.firstMet = Now();
		r.lastDecay = Today();
	}

	bool AmorousImport(RE::Actor* a, Rel& r)
	{
		// once only: if you later break up in Heartbound, Amorous Adventures still lists her - that must not undo it
		if (r.aaImported == 2 && !AmorousLover(a)) r.aaImported = 0;   // (1.3) forgotten and out of their lover factions: open again
		if (r.aaImported || r.stage >= kPartner || r.movedOn || !AmorousLover(a)) return false;
		r.aaImported = 1;
		r.stage = kPartner;
		r.heartbroken = false;
		r.confessed = true;
		r.aff = std::max(r.aff, 70.0f);
		r.trust = std::max(r.trust, 60.0f);
		r.desire = std::max(r.desire, 50.0f);
		spdlog::info("amorous adventures / on demand: {} is your lover there -> Heartbound partner", Name(a));
		return true;
	}

	// OStim On Demand (optional): breaking up there puts her on its blacklist ("OODBlacklist"), its reset puts her into
	// "OODSecondChance"; both drop Skyrim's relationship rank to 1. Heartbound keeps its partners at rank 4 - so a partner
	// seen at rank 4 who is suddenly below it and in one of those factions has just broken up with you in On Demand.
	// Heartbound then breaks up too (same as "End the relationship"), instead of raising the rank again.
	bool OnDemandBreakup(RE::Actor* a, Rel& r)
	{
		static RE::TESFaction* black = nullptr;
		static RE::TESFaction* second = nullptr;
		static bool looked = false;
		static std::unordered_set<RE::FormID> seenLover;
		if (!looked) {
			looked = true;
			if (auto dh = RE::TESDataHandler::GetSingleton()) {
				black = dh->LookupForm<RE::TESFaction>(0x61BFDD, "OOD.esp");    // OODBlacklist
				second = dh->LookupForm<RE::TESFaction>(0x8F54A3, "OOD.esp");   // OODSecondChance
			}
		}
		if (!a || (!black && !second)) return false;
		if (r.stage < kPartner || r.heartbroken || r.movedOn) { seenLover.erase(a->GetFormID()); return false; }
		auto pb = P() ? P()->GetActorBase() : nullptr;
		auto nb = a->GetActorBase();
		auto rel = (pb && nb) ? RE::BGSRelationship::GetRelationship(nb, pb) : nullptr;
		if (!rel) return false;
		if (rel->level.get() == RE::BGSRelationship::RELATIONSHIP_LEVEL::kLover) { seenLover.insert(a->GetFormID()); return false; }
		if (!seenLover.contains(a->GetFormID())) return false;   // not yet at rank 4: Heartbound's own raise is still on its way
		if (!((black && a->IsInFaction(black)) || (second && a->IsInFaction(second)))) return false;
		seenLover.erase(a->GetFormID());
		spdlog::info("ostim on demand: {} broke up with you there -> breakup in Heartbound", Name(a));
		if (r.aff >= 60.0f) LegendeAct("heart_broken", 1.0f, a);
		r.stage = kFriend; Add(r.aff, -25); Add(r.trust, -30);
		Toast(Fill("You broke up with {n}.", a), 2);
		Heartbreak(a, r, true);
		UpdateStage(a, r, false);
		return true;
	}

	Rel& GetRel(RE::Actor* a)
	{
		std::scoped_lock l(g_lock);
		auto [it, fresh] = g_rels.try_emplace(a->GetFormID());
		Rel& r = it->second;
		if (fresh) {
			r.pers11 = 1;
			r.firstMet = Now();
			r.lastSeen = Now();
			r.lastDecay = Today();
			// vanilla relationship as the starting point
			auto pb = P()->GetActorBase();
			auto nb = a->GetActorBase();
			if (pb && nb) {
				if (auto rel = RE::BGSRelationship::GetRelationship(nb, pb)) {
					switch (rel->level.get()) {
					case RE::BGSRelationship::RELATIONSHIP_LEVEL::kLover: r.aff = 70; r.trust = 60; r.desire = 40; break;
					case RE::BGSRelationship::RELATIONSHIP_LEVEL::kAlly: r.aff = 45; r.trust = 50; break;
					case RE::BGSRelationship::RELATIONSHIP_LEVEL::kConfidant: r.aff = 40; r.trust = 45; break;
					case RE::BGSRelationship::RELATIONSHIP_LEVEL::kFriend: r.aff = 30; r.trust = 35; break;
					case RE::BGSRelationship::RELATIONSHIP_LEVEL::kAcquaintance: r.aff = 12; break;
					default: break;
					}
				}
			}
			if (a->IsPlayerTeammate()) r.aff = std::max(r.aff, 25.0f), r.trust = std::max(r.trust, 40.0f);
			if (InFaction(a, 0xC6472)) {   // PlayerMarriedFaction: vanilla spouse
				r.stage = kMarried;
				r.aff = std::max(r.aff, 80.0f);
				r.trust = std::max(r.trust, 70.0f);
				r.desire = std::max(r.desire, 40.0f);
			}
			AmorousImport(a, r);   // your lover in Amorous Adventures: starts as your partner here
			LegendeFirstMeeting(a, r);   // what she has heard of you (Legende, if installed)
			if (r.stage < kPartner) r.stage = AutoStage(r, InterestAllowed(a));
			LegendeBaseline(a, r);
			LegendeHearStories(a, r, 0.0, true);   // (1.1) what {he} has heard of your love life colours the first meeting
			spdlog::info("new relationship {} {:08X} aff {} stage {}", Name(a), a->GetFormID(), r.aff, r.stage);
		}
		return r;
	}

	bool InterestAllowed(RE::Actor* a)
	{
		if (!a) return false;
		if (auto r = FindRel(a->GetFormID())) {
			if (r->friendMode) return false;   // (1.1) friends: no romance between you - that is what you both agreed
			if (r->stage >= kPartner) return true;
		}
		return OrientationFits(a);
	}

	bool OrientationFits(RE::Actor* a)
	{
		if (!a) return false;
		const bool nf = IsFemale(a), pf = IsFemale(P());
		switch (Cfg("interest")) {
		case 1: if (!nf) return false; break;
		case 2: if (nf) return false; break;
		case 3: if (nf == pf) return false; break;
		case 4: if (nf != pf) return false; break;
		default: break;
		}
		const auto t = GetTraits(a);
		if (t.orient == 0 && nf == pf) return false;
		if (t.orient == 2 && nf != pf) return false;
		return true;
	}

	static std::string Lower(std::string s)
	{
		std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return s;
	}

	template <class F>
	static void ForEachEffect(RE::Actor* a, F&& f)
	{
		if (!a) return;
		auto mt = a->AsMagicTarget();
		if (!mt) return;
		if (auto list = mt->GetActiveEffectList())
			for (auto ae : *list)
				if (ae && ae->GetBaseObject() && !ae->flags.any(RE::ActiveEffect::Flag::kInactive)) f(ae->GetBaseObject());
	}

	// -1 unknown/no mod, 0 freshly clean ... 4 filthy
	int DirtTier(RE::Actor* a)
	{
		static std::array<RE::FormID, 5> bis{};
		static bool init = false;
		if (!init) {
			init = true;
			if (auto dh = RE::TESDataHandler::GetSingleton()) {
				const RE::FormID ids[5] = { 0x26, 0x27, 0x28, 0x29, 0x4B };
				for (int i = 0; i < 5; ++i)
					if (auto f = dh->LookupForm(ids[i], "Bathing in Skyrim.esp")) bis[i] = f->GetFormID();
			}
		}
		int tier = -1;
		ForEachEffect(a, [&](RE::EffectSetting* mg) {
			bool fromBis = false;
			for (int i = 0; i < 5; ++i)
				if (bis[i] && mg->GetFormID() == bis[i]) { tier = std::max(tier, i); fromBis = true; }
			// (1.2.5) also when Bathing in Skyrim runs alongside: before, its first effect hid every other mod's stage
			if (!fromBis) {   // Dirt and Blood and similar: by name ("Dirt 1".."Dirt 4")
				const auto n = Lower(mg->GetFullName());
				if (n.find("over time") != std::string::npos) return;
				// Bathing in Skyrim (and its add-ons) only by the FormIDs above: "Not Dirty", "Getting Dirty", the shader effects are no stage
				auto file = mg->GetFile(0);
				if (file && Lower(std::string(file->GetFilename())).find("bathing") != std::string::npos) return;
				if (n.find("not ") != std::string::npos || n.find("getting") != std::string::npos || n.find("nicht") != std::string::npos) return;
				if (n.find("dirt") != std::string::npos || n.find("schmutz") != std::string::npos || n.find("dreck") != std::string::npos) {
					int lvl = -1;   // only a name that says how dirty counts
					// (1.2.5) Dirt and Blood's own names carry no digit: Slightly / Somewhat / Quite Dirty, Covered in Dirt
					if (n.find("slightly") != std::string::npos) lvl = 1;
					else if (n.find("somewhat") != std::string::npos) lvl = 2;
					else if (n.find("quite") != std::string::npos) lvl = 3;
					else if (n.find("covered") != std::string::npos || n.find("filthy") != std::string::npos) lvl = 4;
					for (char c : n) if (c >= '1' && c <= '4') lvl = c - '0';
					if (lvl > 0) tier = std::max(tier, lvl);
				}
			}
		});
		return tier;
	}

	// (1.2.5) only Dirt and Blood's blood stages count (Bathing in Skyrim has none). Before, any effect with "blood"
	// in its name did - vampire and werewolf abilities, other mods' spells, even Dirt and Blood's clean-state speech bonus,
	// which is misnamed "Covered in blood" - and the penalty never went away. Bonuses (positive value changes) never count.
	bool Bloody(RE::Actor* a)
	{
		auto mt = a ? a->AsMagicTarget() : nullptr;
		if (!mt) return false;
		auto list = mt->GetActiveEffectList();
		if (!list) return false;
		for (auto ae : *list) {
			if (!ae || ae->flags.any(RE::ActiveEffect::Flag::kInactive)) continue;
			auto mg = ae->GetBaseObject();
			if (!mg) continue;
			const auto n = Lower(mg->GetFullName());
			if (n.find("blood") == std::string::npos && n.find("blutig") == std::string::npos) continue;
			// from a Dirt and Blood plugin - or, when it was merged into another plugin, a blood stage by its name
			// (Dirt and Blood has four: small/large bloodstains, quite bloody, covered in blood)
			auto file = mg->GetFile(0);
			const bool dirtMod = file && Lower(std::string(file->GetFilename())).find("dirt") != std::string::npos;
			const bool stage = n.find("bloodstain") != std::string::npos || n.find("quite bloody") != std::string::npos ||
			                   n.find("covered in blood") != std::string::npos || n.find("blutig") != std::string::npos;
			if (!dirtMod && !stage) continue;
			if (n.find("disease") != std::string::npos || n.find("vampir") != std::string::npos || n.find("werewolf") != std::string::npos ||
			    n.find("swimming") != std::string::npos) continue;   // Dirt and Blood's "SwimmingBlood" washes it off
			const auto arch = mg->GetArchetype();
			// a side effect, not a stage: Dirt and Blood's speech penalty/bonus is called "Covered in Blood" too and also comes with plain dirt
			if (arch == RE::EffectArchetypes::ArchetypeID::kPeakValueModifier) continue;
			const bool valueChange = arch == RE::EffectArchetypes::ArchetypeID::kValueModifier || arch == RE::EffectArchetypes::ArchetypeID::kPeakValueModifier;
			if (valueChange && !mg->IsDetrimental() && ae->magnitude > 0.0f) continue;   // a bonus, not blood
			return true;
		}
		return false;
	}

	bool Scented(RE::Actor* a)
	{
		bool b = false;
		ForEachEffect(a, [&](RE::EffectSetting* mg) {
			const auto n = Lower(mg->GetFullName());
			if (n.find("lavender") != std::string::npos || n.find("rose") != std::string::npos || n.find("scent") != std::string::npos || n.find("perfume") != std::string::npos) b = true;
		});
		return b;
	}

	float Charm(std::vector<std::pair<std::string, int>>* parts)
	{
		auto p = P();
		if (!p) return 0;
		float total = 10;
		auto add = [&](const char* what, float v) {
			total += v;
			if (parts && std::lround(v) != 0) parts->emplace_back(what, static_cast<int>(std::lround(v)));
		};
		if (parts) parts->emplace_back("Base", 10);
		const float speech = p->AsActorValueOwner()->GetActorValue(RE::ActorValue::kSpeech);
		add("Speech", std::min(30.0f, speech * 0.3f));
		add("Experience", std::min(15.0f, static_cast<float>(p->GetLevel()) * 0.25f));
		int fame = 0;
		for (RE::FormID q : { 0x46EF2u, 0x1CEF6u, 0x1F258u, 0x21555u, 0x1EA59u })
			if (auto quest = RE::TESForm::LookupByID<RE::TESQuest>(q); quest && quest->IsCompleted()) fame += 3;
		add("Fame", static_cast<float>(fame));
		float gear = 0;
		int jewels = 0;
		bool mara = false;
		const bool dressed = p->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody) != nullptr;
		if (!dressed) add("Barely dressed", -5);   // (1.2.5) the rest depends on who looks: RevealEffect
		for (auto& [obj, data] : p->GetInventory()) {
			if (!obj || !data.second || !data.second->IsWorn() || !obj->IsArmor()) continue;
			gear += static_cast<float>(std::max(0, obj->GetGoldValue()));
			if (HasKw(obj, "ArmorJewelry") || HasKw(obj, "VendorItemJewelry")) ++jewels;
			if (obj->GetFormID() == 0xC891B) mara = true;
		}
		add("Clothing & gear", std::min(15.0f, std::log2(1.0f + gear / 60.0f) * 3.0f));
		add("Your outfit", static_cast<float>(OutfitAttraction()));   // per piece, Fable-style (fine, elegant, shabby, your own values)
		add("Jewelry", std::min(8.0f, jewels * 4.0f));
		if (mara) add("Amulet of Mara", 6);
		// cleanliness: Bathing in Skyrim (Renewed) tiers, Dirt and Blood by effect name
		const int tier = DirtTier(p);
		switch (tier) {
		case 0: add("Freshly bathed", 6); break;
		case 2: add("A little dirty", -5); break;
		case 3: add("Dirty", -12); break;
		case 4: add("Filthy", -20); break;
		default: break;
		}
		if (Bloody(p)) add("Covered in blood", -10);
		if (Scented(p)) add("Scented soap", 4);
		return Clamp(total);
	}

	bool InInn()
	{
		auto p = P();
		auto loc = p ? p->GetCurrentLocation() : nullptr;
		for (; loc; loc = loc->parentLoc)
			if (loc->HasKeywordString("LocTypeInn")) return true;
		return false;
	}

	float Attraction(RE::Actor* a)
	{
		if (!a || !InterestAllowed(a)) return 0;
		const auto t = GetTraits(a);
		float v = 16 + Charm() * 0.5f + t.taste + t.libido * 0.12f;
		if (a->GetRace() == P()->GetRace()) v += 6;
		if (t.pers == kPassionate) v += 6;
		if (t.pers == kShy) v -= 4;
		const Rel* r = FindRel(a->GetFormID());
		if (r) v += r->desire * 0.15f + r->aff * 0.05f + r->spark - r->fear * 0.5f;
		v += MenaceEffect(a, r);   // fearsome looks: the bold are drawn in, the shy shrink back
		v += StyleEffect(a, r);    // her taste in your armor: Dwemer, Elven, Imperial … divides opinions
		v += RevealEffect(a, r);   // (1.2.5) skin: desire draws some in, the shy and the proper are put off
		if (const auto lm = GetLegendeMod(a); lm.valid) v += lm.attraction + lm.charm * 0.5f;   // your reputation (Legende)
		// beer goggles: after a few drinks you look better than you are (the mean drunk sees no one kindly)
		if (const int dl = DrunkLevel(a); dl > 0) {
			const int n = DrunkNature(a);
			v += (n == 3 ? 0.0f : n == 2 ? 3.0f : n == 1 ? 9.0f : 6.0f) * static_cast<float>(n == 4 ? std::min(3, dl + 1) : dl);
		}
		return Clamp(v);
	}

	// how open someone is to seeing a friend differently (some never will)
	static float Openness(RE::Actor* a)
	{
		const auto t = GetTraits(a);
		if (Mix(static_cast<std::uint64_t>(a->GetFormID()) + 4242) % 100 < 20) return 0.0f;   // set in their ways
		switch (t.pers) {
		case kPlayful: return 1.3f;
		case kRomantic: return 1.2f;
		case kPassionate: return 1.0f;
		case kShy: return 0.8f;
		case kDevoted: return 0.6f;
		case kBold: return 1.1f;
		case kInfatuated: return 1.5f;
		case kCommanding: return 1.0f;
		case kDomineering: return 0.7f;
		case kClingy: return 1.3f;
		case kFickle: return 1.6f;
		case kAloof: return 0.35f;
		case kGuilt: return 1.0f;
		default: return 0.4f;
		}
	}

	void AddSpark(RE::Actor* a, Rel& r, float amount)
	{
		if (!a || !InterestAllowed(a) || r.movedOn) return;
		const float o = Openness(a);
		if (o <= 0) return;
		r.spark = std::clamp(r.spark + amount * o, 0.0f, 30.0f);
		if (r.friendzoned && r.spark >= 18.0f && Attraction(a) >= 50.0f) {
			r.friendzoned = false;
			r.desire = std::max(r.desire, 20.0f);
			Toast(Fill("Lately {n} looks at you differently... as if {he} saw you for the first time.", a), 1);
			Face(a, "blush", 6);
			spdlog::info("{} left the friendzone (spark {:.1f})", Name(a), r.spark);
		}
	}

	int AutoStage(const Rel& r, bool interested)
	{
		if (r.stage >= kPartner) return r.stage;
		if (r.aff < 10) return kStranger;
		if (r.aff < 30) return kAcquaint;
		if (r.aff < 50) return kFriend;
		return (interested && !r.movedOn && !r.heartbroken && r.desire >= 25) ? kSmitten : kFriend;
	}

	// every personality takes a broken heart differently
	bool StressBridge();   // (1.2.8) further down, with Stress and Fear
	void RejectStress(RE::Actor* a, const Rel& r, float base, bool byYou);

	void Heartbreak(RE::Actor* a, Rel& r, bool byPlayer)
	{
		const auto t = GetTraits(a);
		const double now = Now();
		r.heartbroken = true; r.secret = false; r.confessed = true;
		r.aaImported = 1;   // (1.2) a broken heart here: never taken over again from Amorous Adventures / On Demand
		if (byPlayer) StressFor(12.0f, "breaking up with {n}", a);   // (1.2.8) was +20 for every broken heart, also hers
		r.desire = 0; r.jeal = 0; r.lastHurt = now;
		float days = 7;
		const char* line = "I see. Forget I said anything.";
		bool leaves = false;
		switch (t.pers) {
		case kProud:      days = 2;  line = byPlayer ? "Fine. Your loss - not mine." : "Then we never had this conversation. Understood?"; leaves = true; break;
		case kPassionate: days = 5;  line = byPlayer ? "After everything? Get out of my sight!" : "Don't. Don't you dare look at me like that."; leaves = Rand01() < 0.7f; break;
		case kPlayful:    days = 2;  line = byPlayer ? "Huh. Well... it was fun while it lasted." : "Ha... well. Can't blame a girl for trying, right?"; break;
		case kShy:        days = 10; line = "..."; break;
		case kRomantic:   days = 12; line = byPlayer ? "I thought we were forever. I was a fool." : "I wrote you a letter, you know. I'll burn it tonight."; leaves = Rand01() < 0.4f; break;
		case kDevoted:    days = 18; line = byPlayer ? "If you ever change your mind... I'll still be here." : "It doesn't change anything. I'll still stand by you."; break;
		case kBold:       days = 3;  line = byPlayer ? "Your loss. There are others who'd kill for what you just threw away." : "Hm. Your loss, not mine."; leaves = Rand01() < 0.3f; break;
		case kDomineering: days = 2; line = byPlayer ? "You're leaving ME? No one leaves me. You'll come crawling back - and I'll make you beg." : "Pathetic. You were never worthy of me anyway."; leaves = true; break;
		case kCommanding: days = 3;  line = byPlayer ? "So be it. I don't beg - not even for you." : "Then that's settled. I won't ask twice."; leaves = Rand01() < 0.5f; break;
		case kFickle:     days = 2;  line = byPlayer ? "Eh. It was fun while it lasted. No hard feelings." : "Oh well. Plenty of fish, right?"; break;
		case kAloof:      days = 20; line = byPlayer ? "…I see. Then go." : "Understood."; leaves = Rand01() < 0.5f; break;
		case kGuilt:      days = 10; line = byPlayer ? "Fine. Go. I always knew I wasn't enough for you." : "Of course. Nobody ever stays with me."; break;
		case kClingy:     days = 14; line = byPlayer ? "No… no, please. What did I do? I'll be better, I promise - just don't leave me!" : "Oh. …Of course. Why would you want me."; break;
		case kInfatuated:
			// she does not give up - not yet. After many rejections, perhaps.
			if (!byPlayer && r.rejections < 6 && Rand01() > 0.12f * static_cast<float>(r.rejections)) {
				r.heartbroken = false; r.secret = true; r.confessed = false; r.stage = kSmitten;
				r.desire = std::max(r.desire, 50.0f);
				r.blockedUntil = now + 1.5 + Rand01() * 2.0;
				static const std::vector<const char*> again = { "You don't mean that. You'll see. One day you'll see.", "I'll wait. I'll always wait for you.",
					"No... no, you're just tired. I'll ask you again. I will.", "Then I'll love you enough for both of us." };
				Quote(a, Pick(again), 2);
				Face(a, "sad", 6);
				spdlog::info("infatuated {} keeps hoping (rejections {})", Name(a), r.rejections);
				return;
			}
			days = 25; line = "Fine. FINE. I'll stop. Are you happy now?"; break;
		}
		if (!IsFemale(a) && t.pers == kPlayful && !byPlayer) line = "Ha... well. Can't blame a man for trying, right?";
		r.healDay = now + days;
		r.blockedUntil = now + days;
		Quote(a, line, 2);
		Face(a, t.pers == kProud || t.pers == kPassionate || t.pers == kCommanding || t.pers == kDomineering ? "angry" : "sad", 10);
		if (leaves && a->IsPlayerTeammate()) {
			Quote(a, "I can't stay near you right now. Don't follow me.", 2);
			Toast(Fill("{n} no longer wants to travel with you.", a), 2);
			SendEvent("HB_Initiative", "leave", 0, a);
		}
		spdlog::info("heartbreak {} pers {} heals in {} days", Name(a), PersName(t.pers), days);
	}

	static void HealHeart(RE::Actor* a, Rel& r)
	{
		r.heartbroken = false;
		const auto t = GetTraits(a);
		// some get over it and close the door for good, others keep a spark of hope
		float hope = 0.15f;
		switch (t.pers) {
		case kProud: hope = 0.0f; break;
		case kPassionate: hope = 0.15f; break;
		case kPlayful: hope = 0.6f; break;
		case kShy: hope = 0.45f; break;
		case kRomantic: hope = 0.5f; break;
		case kDevoted: hope = 0.85f; break;
		case kBold: hope = 0.4f; break;
		case kInfatuated: hope = 1.0f; break;
		case kCommanding: hope = 0.2f; break;
		case kDomineering: hope = 0.1f; break;
		case kClingy: hope = 0.8f; break;
		case kFickle: hope = 0.5f; break;
		case kAloof: hope = 0.3f; break;
		case kGuilt: hope = 0.7f; break;
		}
		if (r.rejections >= 2) hope *= 0.3f;
		if (Rand01() < hope) {
			r.desire = 15;
			Toast(Fill("{n} seems to have found peace with you again.", a), 0);
		} else {
			r.movedOn = true;
			Toast(Fill("{n} is over you. {He} is friendly - but nothing more.", a), 0);
		}
		spdlog::info("heart healed {} -> movedOn {}", Name(a), r.movedOn);
	}

	const char* StageName(int stage, bool female)
	{
		switch (stage) {
		case kStranger: return "Stranger";
		case kAcquaint: return "Acquaintance";
		case kFriend: return "Friend";
		case kSmitten: return "Smitten";
		case kPartner: return "Partner";
		case kEngaged: return "Engaged";
		case kMarried: return female ? "Wife" : "Husband";
		default: return "?";
		}
	}
	const char* PersName(int p) { return p >= 0 && p < kPersCount ? kPersNames[p] : "?"; }

	bool TakesLead(RE::Actor* a)
	{
		if (!a) return false;
		if (Rel* r = FindRel(a->GetFormID()); r && r->leadOverride >= 0) return r->leadOverride == 1;
		const int p = GetTraits(a).pers;
		return p == kCommanding || p == kDomineering;
	}

	int LeadsScene(RE::Actor* a)
	{
		if (!a) return -1;
		if (Rel* r = FindRel(a->GetFormID()); r && r->leadOverride >= 0) return r->leadOverride;
		const int pers = GetTraits(a).pers;
		auto pl = RE::PlayerCharacter::GetSingleton();
		if (IsFemale(a) && pl && IsFemale(pl)) {   // two women: the old setting, Commanding now among the leaders
			const int role = Cfg("ffRole");
			if (role == 1) return 1;
			if (role == 2) return 0;
			return pers == kPassionate || pers == kPlayful || pers == kProud || pers == kBold || pers == kCommanding || pers == kDomineering ? 1 : 0;
		}
		return pers == kCommanding || pers == kDomineering ? 1 : -1;
	}
	bool AutoLeads(RE::Actor* a, std::string* why)
	{
		// (1.5) the partner leads the scene: OStim's automatic mode for this scene alone
		const int mode = Cfg("sexAuto");   // 0 off, 1 always, 2 by nature and mood
		auto say = [&](std::string s) { if (why) *why = std::move(s); };
		if (!a || mode == 0) { say("off"); return false; }
		if (mode == 1) { say("always"); return true; }
		Rel* r = FindRel(a->GetFormID());
		if (!r) { say("not met"); return false; }
		if (r->jeal >= 50.0f || Now() - r->lastHurt < 0.5 || r->content < 40.0f) { say("hurt, jealous or unhappy - leaves it to you"); return false; }
		float c = 0.3f;
		switch (GetTraits(a).pers) {
		case kCommanding: case kDomineering: c = 0.85f; break;
		case kBold: case kPassionate: c = 0.6f; break;
		case kPlayful: case kProud: case kInfatuated: c = 0.4f; break;
		case kRomantic: case kDevoted: case kFickle: c = 0.3f; break;
		case kClingy: case kGuilt: c = 0.2f; break;
		case kShy: case kAloof: c = 0.1f; break;
		default: break;
		}
		c += std::clamp((r->desire - 50.0f) / 200.0f, -0.15f, 0.25f);   // longing makes bold
		if (LeadsScene(a) == 1) c += 0.15f;
		c = std::clamp(c, 0.05f, 0.95f);
		const float roll = Rand01();
		say(std::format("nature {} desire {:.0f} chance {:.2f} roll {:.2f}", GetTraits(a).pers, r->desire, c, roll));
		return roll < c;
	}
	const char* CatName(int c) { return c >= 0 && c < kCatCount ? kCatNames[c] : "Other"; }

	std::string Fill(std::string s, RE::Actor* a)
	{
		const bool f = IsFemale(a);
		s = TrGender(Tr(s), f);   // (1.2) the text in the player's language - {male|female} words picked first
		const std::pair<const char*, const char*> rep[] = {
			{ "{n}", nullptr }, { "{he}", f ? "she" : "he" }, { "{He}", f ? "She" : "He" }, { "{him}", f ? "her" : "him" },
			{ "{his}", f ? "her" : "his" }, { "{His}", f ? "Her" : "His" }, { "{himself}", f ? "herself" : "himself" }
		};
        for (auto& [k, v] : rep) {
			const std::string val = v ? Tr(v) : Name(a);   // (1.2) pronouns from the translation too (or {male|female} in the text)
			for (size_t p = s.find(k); p != std::string::npos; p = s.find(k, p + val.size())) s.replace(p, std::strlen(k), val);
		}
		return s;
	}

	void UpdateStage(RE::Actor* a, Rel& r, bool announce)
	{
		if (r.stage >= kPartner) return;
		if (r.friendMode) { r.stage = kFriend; r.secret = false; return; }   // (1.1) friends stay friends - the friendship has its own levels
		const int ns = AutoStage(r, InterestAllowed(a));
		if (ns == r.stage) return;
		const int old = r.stage;
		r.stage = ns;
		if (!announce) return;
		if (ns > old) {
			if (ns == kSmitten) {
				if (!r.confessed && r.kisses == 0 && r.lastFlirt < 0 && r.intimate == 0) {
					r.secret = true;   // no announcement - only little signs, until the confession
					spdlog::info("{} secretly fell in love", Name(a));
				} else {
					Toast(Fill("♥ {n} has fallen for you.", a), 4);
					Face(a, "love", 6);
				}
			} else if (ns == kFriend) {
				Toast(Fill("You and {n} are friends now.", a), 4);
			} else if (ns == kAcquaint) {
				Toast(Fill("You have made {n}'s acquaintance.", a), 0);
			}
		} else if (old == kSmitten) {
			if (!r.secret) Toast(Fill("{n}'s feelings for you have cooled.", a), 2);
			r.secret = false;
		}
	}

	int ShownStage(const Rel& r) { return (r.secret && r.stage == kSmitten) ? kFriend : r.stage; }

	bool AcceptsOthers(RE::Actor* a, const Rel& r)
	{
		const int mode = Cfg("polyMode");
		if (mode == 2) return true;
		if (mode == 0) return false;
		if (r.polyOverride >= 0) return r.polyOverride == 1;
		return GetTraits(a).poly;
	}

	int PartnerCount()
	{
		std::scoped_lock l(g_lock);
		int n = 0;
		for (auto& [id, r] : g_rels)
			if (r.stage >= kPartner) ++n;
		return n;
	}

	std::string MoodKey(const Rel& r)
	{
		const double now = Now();
		if (r.jeal >= 50) return "jealous";
		if (now - r.lastHurt < 0.5) return "hurt";
		if (r.stage >= kSmitten && r.desire >= 70) return "longing";
		if (r.aff >= 80) return "love";
		if (r.aff >= 50) return "fond";
		if (r.aff >= 25) return "friendly";
		return "reserved";
	}

	std::string MoodText(RE::Actor* a, const Rel& r)
	{
		const auto k = MoodKey(r);
		if (r.friendMode) {
			if (Now() < r.fStrainUntil) return Fill("Things are a little awkward between you right now.", a);
			if (r.fMore == 1) return Fill("{He} is still thinking about what you asked {him}.", a);
			if (r.fLevel >= 3) return Fill(r.fwb ? "Your best friend - and a little more, when you both want it." : "Your best friend. {He} would go through fire for you.", a);
			if (r.fLevel == 2) return Fill("A close friend. {He} tells you things {he} tells no one else.", a);
			if (r.fLevel == 1) return Fill("A good friend. {He} is always glad to see you.", a);
			return Fill("A friend. You get along well.", a);
		}
		if (r.heartbroken && r.stage < kPartner) return Fill("{He} keeps {his} distance. The rejection still hurts.", a);
		if (r.movedOn && r.stage < kPartner) return Fill("{He} has moved on. Friendly, but the door is closed.", a);
		if (r.friendzoned && r.stage < kPartner) return Fill("{He} sees you as a good friend - nothing more. For now.", a);
		if (r.neglected) return Fill("{He} feels neglected - you have hardly been there for {him}.", a);
		if (r.secret && r.stage == kSmitten) {
			if (r.jeal >= 30) return Fill("{He} has been quiet lately. Something about you and others seems to bother {him}.", a);
			return Fill("Sometimes you catch {him} looking at you - and {he} quickly looks away.", a);
		}
		if (k == "jealous") return Fill("{He} seems hurt and withdrawn. Jealousy gnaws at {him}.", a);
		if (k == "hurt") return Fill("{He} is hurt and avoids your gaze.", a);
		if (k == "longing") return Fill("{His} gaze lingers on your lips.", a);
		if (k == "love") return Fill("{He} lights up the moment {he} sees you.", a);
		if (k == "fond") return Fill("{He} loves being close to you.", a);
		if (k == "friendly") return Fill("{He} is warm and friendly toward you.", a);
		return Fill("{He} is still reserved around you.", a);
	}

	// ================================================================== chances
	namespace
	{
		int PersMod(int pers, const std::string& act)
		{
			if (pers == kShy) return act == "flirt" ? -10 : act == "compliment" ? 6 : act == "kiss" ? -6 : act == "intimate" ? -10 : 0;
			if (pers == kPassionate) return act == "flirt" ? 10 : act == "intimate" ? 15 : act == "kiss" ? 6 : 0;
			if (pers == kRomantic) return act == "compliment" ? 10 : act == "kiss" ? 6 : act == "propose" ? 10 : act == "date" ? 10 : 0;
			if (pers == kPlayful) return act == "flirt" ? 12 : act == "talk" ? 4 : 0;
			if (pers == kProud) return act == "compliment" ? -10 : act == "apologize" ? -15 : act == "relationship" ? -6 : 0;
			if (pers == kDevoted) return act == "relationship" ? 10 : act == "propose" ? 8 : act == "flirt" ? -4 : 0;
			if (pers == kBold) return act == "flirt" ? 12 : act == "intimate" ? 18 : act == "kiss" ? 8 : act == "compliment" ? -4 : 0;
			// (1.1) Domineering: craves admiration, is not asked - she decides; she does not forgive easily
			if (pers == kDomineering) return act == "compliment" ? 14 : act == "flirt" ? 4 : act == "intimate" ? 10 : act == "kiss" ? 4 : act == "apologize" ? -20 : act == "relationship" ? -15 : act == "propose" ? -10 : act == "carry" ? -40 : 0;
			if (pers == kCommanding) return act == "flirt" ? 10 : act == "intimate" ? 12 : act == "kiss" ? 6 : act == "compliment" ? -6 : act == "carry" ? -40 : act == "relationship" ? -4 : 0;
			if (pers == kFickle) return act == "flirt" ? 14 : act == "date" ? 10 : act == "dance" ? 10 : act == "kiss" ? 8 : act == "relationship" ? -8 : act == "propose" ? -15 : 0;   // (1.1) easy to win, hard to keep
			if (pers == kAloof) return act == "flirt" ? -10 : act == "kiss" ? -8 : act == "compliment" ? -4 : act == "hands" ? -6 : act == "talk" ? 6 : 0;   // (1.1) slow to thaw
			if (pers == kGuilt) return act == "apologize" ? 15 : act == "compliment" ? 8 : 0;
			if (pers == kClingy) return act == "compliment" ? 12 : act == "relationship" ? 12 : act == "date" ? 8 : act == "kiss" ? 6 : act == "flirt" ? 6 : act == "apologize" ? 12 : act == "hands" ? 10 : 0;   // (1.1) any sign of love is welcome
			if (pers == kInfatuated) return act == "flirt" ? 15 : act == "relationship" ? 15 : act == "compliment" ? 10 : act == "kiss" ? 10 : act == "date" ? 12 : 0;
			return 0;
		}

		bool Near(RE::Actor* a, float dist = 500.0f)
		{
			return a && a->Is3DLoaded() && a->GetPosition().GetDistance(P()->GetPosition()) <= dist;
		}

		struct Eval
		{
			int chance = -1;
			std::string reason;
		};

		Eval Evaluate(RE::Actor* a, const std::string& act)
		{
			Eval e;
			if (!a) return e;
			std::scoped_lock l(g_lock);
			Rel* rp = FindRel(a->GetFormID());
			Rel tmp;
			const Rel& r = rp ? *rp : tmp;
			const auto t = GetTraits(a);
			const float des = rp ? FeltDesire(a, r) : r.desire;   // (1.2.7) with OSL Aroused: desire coloured by arousal
			const bool interested = InterestAllowed(a);
			const float attr = Attraction(a);
			const float charm = Charm() + GetLegendeMod(a).charm;   // reputation (Legende) counts as charm with her
			const double now = Now();
			const int pm = PersMod(t.pers, act) + static_cast<int>(DiffMod());
			const bool partner = r.stage >= kPartner;
			auto need = [&](bool ok, const std::string& why) { if (!ok && e.reason.empty()) e.reason = why; return ok; };
			const bool romance = act == "flirt" || act == "kiss" || act == "intimate" || act == "date" || act == "relationship" || act == "bed";
			if (romance && !partner) {
				if (r.movedOn) need(false, Fill("{He} is over you - and wants to keep it that way.", a));
				else if (r.heartbroken) need(false, Fill("{His} heart is still broken. Give {him} time.", a));
			}
			const int fzPenalty = (romance && r.friendzoned && !partner) ? 35 : 0;
			// (1.1) friendship: its own actions; between friends nothing romantic - unless best friends agreed on more
			if (act.starts_with("fr_")) {
				std::string why;
				e.chance = FriendEval(a, r, act, why);
				if (!why.empty()) { e.reason = why; e.chance = -1; }
				return e;
			}
			const bool fwbF = r.friendMode && r.fwb;
			if (r.friendMode) {
				const bool tender = act == "flirt" || act == "kiss" || act == "hands" || act == "embrace" || act == "carry" || act == "date" || act == "relationship" ||
				                    act == "propose" || act == "whisper" || act == "marry_private" || act == "marry_temple" || act == "poly_talk";
				if (tender || ((act == "intimate" || act == "bed") && !fwbF)) need(false, Fill("You and {n} are friends - nothing more. That's what you agreed.", a));
			}
			{
				// her husband is right here: nothing that would give the two of you away
				RE::Actor* sn = nullptr;
				if (auto sp = Spouse(a, &sn); sp && sn) {
					const bool giveaway = act == "flirt" || act == "kiss" || act == "intimate" || act == "bed" || act == "hands" || act == "embrace" || act == "carry" || act == "whisper" || act == "dance";
					if (giveaway) need(false, Fill(sp->IsFemale() ? "Not with {his} wife right there!" : "Not with {his} husband right there!", a));
				}
			}

			if (act == "talk") {
				e.chance = 100;
			} else if (act == "compliment") {
				need(now - r.lastCompliment > 0.25, "You paid a compliment only a little while ago.");
				e.chance = ClampI(35 + charm * 0.35f + r.aff * 0.35f + pm, 5, 97);
			} else if (act == "flirt") {
				need(interested, Fill("{He} has no romantic interest in you.", a));
				need(now - r.lastFlirt > 0.12, "Give it some time before flirting again.");
				e.chance = ClampI(12 + charm * 0.3f + r.aff * 0.35f + attr * 0.35f + pm, 3, 97);
			} else if (act == "gift") {
				e.chance = 100;
			} else if (act == "hug") {
				need(r.stage >= kFriend || des >= 30, "You don't know each other well enough yet.");
				e.chance = (partner || (r.friendMode && r.fLevel >= 1 && now >= r.fStrainUntil)) ? 100 : ClampI(35 + r.aff * 0.5f + r.trust * 0.2f + pm + (r.friendMode ? 15 : 0));
			} else if (act == "hands" || act == "embrace") {
				need(r.stage >= kSmitten || r.affair, Fill("That's for when {he} has feelings for you.", a));
				e.chance = partner ? 100 : ClampI(40 + r.aff * 0.45f + des * 0.2f + pm, 5, 98);
			} else if (act == "carry") {
				need(r.stage >= kPartner || r.affair, "Only with someone who's yours.");
				e.chance = ClampI(55 + r.aff * 0.35f + pm + (t.pers == kProud ? -25 : 0) + (t.pers == kPlayful || t.pers == kRomantic ? 15 : 0), 5, 99);
			} else if (act == "kiss") {
				const int minS = Cfg("minStageKiss");
				need(interested, Fill("{He} has no romantic interest in you.", a));
				need(r.stage >= minS || des >= 45, Tf("Only from “{0}” on – or with more desire.", { Tr(StageName(minS, IsFemale(a))) }));
				e.chance = partner ? 97 : ClampI(8 + r.aff * 0.4f + des * 0.5f + attr * 0.2f + pm);
			} else if (act == "intimate") {
				const int minS = Cfg("minStageSex");
				need(interested || fwbF, Fill("{He} has no romantic interest in you.", a));
				need(r.stage >= minS || fwbF || (des >= 70 && attr >= 60), Tf("Only from “{0}” on – or when desire runs high enough.", { Tr(StageName(minS, IsFemale(a))) }));
				e.chance = fwbF ? ClampI(30 + r.fBond * 0.3f + t.libido * 0.35f + pm, 5, 95)
				                : ClampI(des * 0.6f + r.aff * 0.25f + t.libido * 0.25f - 22 + (partner ? 30 : 0) + pm, 3, 98);
			} else if (act == "whisper") {
				auto sp = FindSpecial(a);
				need(sp && sp->invite, "Nothing to whisper about.");
				need(interested, Fill("{He} has no romantic interest in you.", a));
				need(r.stage >= kSmitten || r.affair || des >= 45, Fill("{He} doesn't feel that close to you yet.", a));
				need(!g_rdv.active, "You already have a date planned.");
				need(Near(a, 300.0f), Fill("Get close enough to whisper in {his} ear.", a));
				e.chance = ClampI(25 + des * 0.5f + r.aff * 0.3f + pm, 5, 95);
			} else if (act == "dance") {
				need(InInn() || (P()->GetParentCell() && !P()->GetParentCell()->IsInteriorCell()), "Find a tavern - or an open sky.");
				need(Near(a, 900.0f), Fill("{He} has to be here with you.", a));
				need(r.stage >= kFriend || r.affair, "You should be friends at least.");
				e.chance = ClampI(30 + r.aff * 0.45f + des * 0.2f + pm + (t.pers == kShy ? -15 : 0) + (t.pers == kPlayful || t.pers == kRomantic ? 10 : 0), 5, 97);
			} else if (act == "dinner") {
				need(InInn(), "Only in an inn or a tavern.");
				need(Near(a, 900.0f), Fill("{He} has to be here with you.", a));
				need(r.stage >= kFriend || r.affair, "You should be friends at least.");
				need(!g_rdv.active, "You already have a date planned.");
				need(now - r.lastDinner > 0.5, "You only just ate together.");
				e.chance = ClampI(35 + r.aff * 0.5f + r.trust * 0.2f + pm + (partner ? 25 : 0), 5, 99);
			} else if (act == "date") {
				need(interested, Fill("{He} has no romantic interest in you.", a));
				need(r.stage >= kSmitten || r.affair, "Only once you have fallen for each other.");
				need(!g_rdv.active, "You already have a date planned.");
				need(now >= r.blockedUntil, Fill("{He} is still hurt that you stood {him} up.", a));
				e.chance = ClampI(30 + r.aff * 0.5f + des * 0.3f + pm);
			} else if (act == "relationship") {
				need(interested, Fill("{He} has no romantic interest in you.", a));
				need(r.stage == kSmitten, "You need to be in love with each other.");
				need(r.aff >= 55, "Affection isn't high enough yet (55 needed).");
				const int maxP = Cfg("maxPartners");
				need(maxP == 0 || PartnerCount() < maxP, "You already have the maximum number of partners you set.");
				e.chance = ClampI(r.aff * 0.6f + r.trust * 0.3f + attr * 0.2f - 20 + pm);
			} else if (act == "propose") {
				need(r.stage == kPartner, "Only once you are in a committed relationship.");
				need(r.aff >= 75 && r.trust >= 50, "Affection (75) and trust (50) aren't high enough yet.");
				need(now - r.lastPropose > 3.0, "Give the question some time.");
				e.chance = ClampI(r.aff * 0.7f + r.trust * 0.3f - 15 + pm);
			} else if (act == "marry_private" || act == "marry_temple") {
				need(r.stage == kEngaged, "Only after the engagement.");
				e.chance = 100;
			} else if (act == "apologize") {
				need(r.jeal >= 10 || now - r.lastHurt < 2.0, Fill("There is nothing you need to apologize to {him} for.", a));
				e.chance = ClampI(20 + r.trust * 0.6f + r.aff * 0.3f - r.jeal * 0.3f + pm);
			} else if (act == "breakup") {
				need(partner, "You aren't a couple.");
				e.chance = 100;
			} else if (act == "bed" || act == "sleep") {
				need(r.stage >= Cfg("bedMinStage") || r.affair || fwbF, "You aren't close enough for that yet.");
				e.chance = 100;
			} else if (act == "poly_talk") {
				need(partner && Cfg("polyMode") == 1, "Only with partners, when “Depends on personality” is set.");
				need(!AcceptsOthers(a, r), Fill("{He} is already fine with it.", a));
				e.chance = t.pers == kDevoted ? 3 : ClampI(r.aff * 0.4f + r.trust * 0.4f - 25 + (t.pers == kPassionate || t.pers == kPlayful ? 15 : 0));
			}
			if (fzPenalty && e.chance > 0 && e.chance < 100) e.chance = std::max(2, e.chance - fzPenalty);
			if ((act == "kiss" || act == "intimate" || act == "hug" || act == "bed") && e.chance > 0 && e.chance < 100) {
				const int dt = DirtTier(P());
				const int pen = dt >= 4 ? 25 : (dt == 3 ? 12 : 0) + (Bloody(P()) ? 8 : 0);
				if (pen && t.libido < 85) { e.chance = std::max(2, e.chance - pen); }
			}
			// she is afraid of you: nothing tender is easy any more
			if (r.fear > 5.0f && e.chance > 0 && e.chance < 100 && act != "apologize" && act != "breakup")
				e.chance = std::max(2, e.chance - static_cast<int>(r.fear * 0.7f));
			// drink (Fable): it loosens some up and turns others sour - depending on her
			if (const int dl = DrunkLevel(a); dl > 0 && e.chance > 0 && e.chance < 100) {
				const int n = DrunkNature(a);
				const int lv = n == 4 ? std::min(3, dl + 1) : dl;   // she can't hold it: one level further gone
				const bool tender = act == "kiss" || act == "hug" || act == "embrace" || act == "hands" || act == "flirt" || act == "compliment" || act == "carry" || act == "dance";
				const bool bold = act == "intimate" || act == "bed";
				const bool big = act == "propose" || act == "relationship" || act == "marry_private" || act == "marry_temple";
				int mod = 0;
				if (n == 0 || n == 4) mod = (tender ? 7 : bold ? 6 : big ? 8 : 3) * lv;
				else if (n == 1) mod = (tender ? 9 : bold ? 14 : big ? 6 : 3) * lv;
				else if (n == 2) mod = (act == "hug" || act == "embrace" || act == "talk" ? 8 : bold ? -6 : 2) * lv;
				else mod = -8 * lv;
				if (big && lv >= 3 && n != 3) mod += 25;   // sturzbetrunken: "Marry you? ...Sure! Why not!"
				e.chance = std::clamp(e.chance + mod, 2, 98);
			}
			if (!e.reason.empty()) e.chance = -1;
			return e;
		}
	}

	int Chance(RE::Actor* a, const std::string& action) { return Evaluate(a, action).chance; }
	std::string Unavailable(RE::Actor* a, const std::string& action) { return Evaluate(a, action).reason; }

	// ================================================================== texts
	namespace Txt
	{
		const std::vector<const char*> talk = {
			"It's good to see you. How was your day?", "Tell me about your travels – I love listening to you.",
			"Sometimes I wonder where the road will take you next.", "You have a way of making people laugh.",
			"Stay a moment longer.", "I like talking with you." };
		const std::vector<const char*> complimentOk = {
			"Oh… thank you. That's lovely to hear.", "Now you're making me blush.", "That's the sweetest thing I've heard all day.",
			"Stop it, or I'll turn red.", "You really know just what to say." };
		const std::vector<const char*> complimentBad = { "Hm. Spare me the flattery.", "I bet you say that to everyone.", "Really? That sounded rehearsed." };
		// (1.2) people who barely know you (stranger, acquaintance): no "I love listening to you", no "best friend"
		const std::vector<const char*> talkNew = {
			"Hello there. What can I do for you?", "Well met. What brings you my way?", "Not many people stop to talk to me. Thank you.",
			"Hm? Oh - hello.", "You seem friendly enough. What's on your mind?", "Strange times, aren't they? Still, it's nice to talk." };
		const std::vector<const char*> complimentNewOk = {
			"Oh! That's... kind of you to say.", "We've only just met, and already compliments?", "Thank you. I don't hear that often." };
		const std::vector<const char*> complimentNewBad = { "We've barely met. Save the flattery.", "Do you say that to everyone you meet?", "Hm. I don't even know your name." };
		const std::vector<const char*> flirtNewOk = { "My, you don't waste any time, do you?", "Forward, aren't you? ...I don't mind.", "We've only just met. But go on." };
		const std::vector<const char*> flirtNewBad = { "I don't even know you.", "Slow down - we've only just met.", "You're a stranger to me. Let's keep it that way for now." };
		const std::vector<const char*> flirtOk = {
			"Is that a flirt? …Don't stop.", "You're dangerous, you know that?", "When you look at me like that, I forget what I was going to say.",
			"Maybe I could be persuaded…", "Bold. I like that." };
		const std::vector<const char*> flirtBad = { "Better not.", "Not here. Not like this.", "Nice try.", "I think you've got the wrong idea." };
		const std::vector<const char*> flirtNoInterest = { "You're sweet – but not the way you think.", "I like you… as a friend." };
		const std::vector<const char*> hugOk = { "Come here.", "I needed that.", "Hold me a little longer." };
		const std::vector<const char*> hugBad = { "Slowly, please.", "This is too fast for me." };
		const std::vector<const char*> kissOk = { "Finally.", "I was wondering when you'd dare.", "Again…", "Mmm. You may do that more often." };
		const std::vector<const char*> kissBad = { "Not… not now.", "I'm not ready yet.", "Hey! What are you doing?" };
		const std::vector<const char*> sexOk = { "I thought you'd never ask.", "Come with me.", "I want you. Now.", "Then show me how much." };
		const std::vector<const char*> sexBad = { "Not today.", "We're not there yet.", "I'm not in the mood right now." };
		const std::vector<const char*> relOk = { "Yes. Yes! I hoped you would ask.", "The two of us… that feels right.", "I'm yours." };
		const std::vector<const char*> relBad = { "I… need more time.", "Ask me again later.", "I'm not sure." };
		const std::vector<const char*> proposeOk = { "Yes! By all the Divines – yes!", "I want to marry you. Nothing would make me happier.", "I've waited so long for you to ask." };
		const std::vector<const char*> proposeBad = { "It's too soon for me.", "I love you… but not yet." };
		const std::vector<const char*> apologyOk = { "…All right. But don't ever do that to me again.", "I forgive you. This time.", "Thank you for saying it." };
		const std::vector<const char*> apologyBad = { "Words are cheap.", "Leave me alone. Please.", "I can't talk about this right now." };
		const std::vector<const char*> giftLove = { "It's beautiful! How did you know?", "Exactly my taste. Thank you!", "You know me better than I thought." };
		const std::vector<const char*> giftGood = { "For me? Thank you.", "How thoughtful of you.", "That truly makes me happy." };
		const std::vector<const char*> giftAgain = { "You already gave me that.", "Another one? I still have the last one.", "Again? You don't have to keep giving me the same thing." };
		const std::vector<const char*> giftMeh = { "Oh. Thanks… I suppose.", "What am I supposed to do with this?", "It's not really my thing." };
		const std::vector<const char*> jealous = {
			"{n} saw you. {His} look says more than a thousand words.", "{n} turns away – {he} is visibly hurt.",
			"You feel {n}'s eyes on your back. {He} is jealous." };
		const std::vector<const char*> missYou = { "There you are! I missed you.", "You're back at last.", "I thought of you every day." };
	}

	void Say(RE::Actor* a, const std::string& key)
	{
		static const std::map<std::string, std::vector<const char*>, std::less<>> pools = {
			{ "npcgift", { "I was thinking of you. Here – this is for you.", "This reminded me of you.", "Just a little something. Because you're you." } },
			{ "gift_keep", { "Fine… then I'll keep it.", "Oh. What a pity." } },
			{ "meet_wait", { "I'll be waiting for you. Don't keep me waiting.", "I'm counting the hours.", "Come alone." } },
			{ "meet_home", { "The door is open. Come quietly.", "I'll leave the door open for you." } },
			{ "bed_after", { "Stay a little longer…", "I could lie here like this forever." } },
			{ "morning", { "Good morning, you.", "Did you sleep well? I did.", "I love waking up next to you." } },
			{ "noplace", { "It's too crowded here… another time.", "Not here. Too many eyes." } },
			{ "nobed", { "There's no bed for us here.", "Where are we supposed to lie down?" } },
			{ "kiss_short", { "Mmm. Come back soon.", "More of that later." } },
			// a moment afterwards, then a goodbye - nobody just turns on their heel after a kiss
			{ "after_tender", { "Mmm… I needed that.", "Stay a moment. Just like this.", "You always know when I need it." } },
			{ "after_dance", { "You dance better than you let on.", "My heart's still racing.", "Again sometime? Promise?" } },
			{ "after_sex", { "Mmm… don't go just yet.", "I'll be thinking about that all day.", "You'll be the death of me." } },
			{ "farewell", { "I should get back to it. See you later?", "Don't be a stranger.", "Come find me later.", "Duty calls. Until later." } },
		};
		if (key == "after_sex" && FirstTimeWords(a)) return;   // (1.2.4) a first time together: those words instead
		if (auto it = pools.find(key); it != pools.end()) Quote(a, Pick(it->second), key == "gift_keep" || key == "noplace" || key == "nobed" ? 2 : 1);
	}

	// someone only talks to you face to face, and you only see what happens in sight
	bool InReach(RE::Actor* a, float maxDist)
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		if (!a || !p || a == p) return true;
		if (!a->Is3DLoaded() || a->GetParentCell() != p->GetParentCell()) return false;
		return a->GetPosition().GetDistance(p->GetPosition()) <= maxDist;
	}

	void Quote(RE::Actor* a, const std::string& generic, int kind)
	{
		if (!InReach(a, 300.0f)) { spdlog::info("quote held back, {} too far away: {}", Name(a), generic); return; }
		if (a && !a->IsPlayerRef()) SendEvent("HB_Initiative", "look_at", 6.0f, a);   // whoever speaks to you looks at you
		const std::string text = Persona(a, generic);
		if (Cfg("voice")) Speak(a, text);
		if (!Cfg("quotes")) return;
		Toast(Name(a) + ": “" + Fill(text, a) + "”", kind);
	}

	// a narration line that contains spoken words in quotes: the words are heard, the whole line is shown
	void Narrate(const std::string& generic, RE::Actor* a, int kind)
	{
		if (!InReach(a, 1000.0f)) { spdlog::info("narration held back, {} out of sight: {}", Name(a), generic); return; }
		std::string raw = generic;
		const auto b = raw.find('"');
		const auto e = b == std::string::npos ? b : raw.find('"', b + 1);
		if (e != std::string::npos) {
			const std::string said = Persona(a, raw.substr(b + 1, e - b - 1));
			raw = raw.substr(0, b + 1) + said + raw.substr(e);
			if (Cfg("voice") && said.find('{') == std::string::npos) Speak(a, said);
		}
		Toast(Fill(raw, a), kind);
	}

	// ================================================================== voice
	namespace
	{
		std::uint32_t Fnv1a(const std::string& t)
		{
			std::uint32_t h = 0x811C9DC5u;
			for (unsigned char c : t) h = (h ^ c) * 0x01000193u;
			return h;
		}

		// vanilla voice type -> one of Heartbound's voices (similar character); none = stays silent
		const char* AutoFolder(RE::Actor* a)
		{
			auto npc = a ? a->GetActorBase() : nullptr;
			auto vt = npc ? npc->GetVoiceType() : nullptr;
			if (!vt) return nullptr;
			if (auto f = VoicePackByType(vt->GetFormID())) return f;   // an added voice pack names this voice type
			switch (vt->GetFormID()) {
			case 0x13ADC: case 0x13BC3: case 0x13AE5: return "femaleyoungeager";        // young eager, shrill, coward
			case 0x13ADD: case 0x13ADE: case 0x13AE7: case 0x13AE3:                    // even toned, commoner, nord, commander
			case 0x14432: case 0x1B080: return "femaleeventoned";                     // Delphine, Karliah
			case 0x13AE0: case 0x13AE4: case 0x13AF1: case 0x13AF3:                    // sultry, condescending, elf haughty, dark elf
			case 0x1BDB5: case 0x3B5A2: case 0x9F17B: case 0x3924E: return "femalesultry";   // Astrid, Vex, Maven, Mirabelle
			default: break;
			}
			// a voice of their own from another mod (custom followers, NPC overhauls), or a man: an added voice pack for
			// their sex and nature if there is one - Heartbound itself ships only women's voices, men stay silent without a pack
			if (auto f = VoicePackFallback(npc->GetSex() == RE::SEX::kFemale, GetTraits(a).pers)) return f;
			if (npc->GetSex() != RE::SEX::kFemale) return nullptr;
			switch (GetTraits(a).pers) {
			case kShy: case kInfatuated: case kPlayful: case kClingy: case kFickle: return "femaleyoungeager";
			case kProud: case kRomantic: case kCommanding: case kDomineering: return "femalesultry";
			default: return "femaleeventoned";
			}
		}
	}

	const char* AutoVoiceFolder(RE::Actor* a) { return AutoFolder(a); }

	// (1.3) the voice picked on {his} page wins, as long as that voice is still installed
	const char* VoiceFolderOf(RE::Actor* a)
	{
		auto npc = a ? a->GetActorBase() : nullptr;
		if (!npc) return nullptr;
		if (const Rel* r = FindRel(a->GetFormID()); r && r->voicePick)
			for (const bool female : { true, false })
				for (auto& c : VoiceChoices(female))
					if (VoiceHash(c.folder) == static_cast<std::uint32_t>(r->voicePick)) return c.folder;
		return AutoFolder(a);
	}
	namespace { const char* VoiceFolder(RE::Actor* a) { return VoiceFolderOf(a); } }

	std::string StripTags(const std::string& s)
	{
			std::string o;
			int depth = 0;
			for (char c : s) {
				if (c == '[') { depth++; continue; }
				if (c == ']') { if (depth) depth--; continue; }
				if (!depth) o += c;
			}
			std::string t;   // collapse double spaces left behind
			for (char c : o) if (!(c == ' ' && (t.empty() || t.back() == ' '))) t += c;
			while (!t.empty() && t.back() == ' ') t.pop_back();
			return t;
		}
	namespace
	{
		// Data\SKSE\Plugins\Herzensband\persona_<voice>.txt: "generic line<TAB>her line" (several rows per line allowed)
		const std::unordered_map<std::string, std::vector<std::string>>* PersonaTable(const char* folder)
		{
			static std::map<std::string, std::unordered_map<std::string, std::vector<std::string>>> cache;
			if (auto it = cache.find(folder); it != cache.end()) return it->second.empty() ? nullptr : &it->second;
			auto& m = cache[folder];
			std::ifstream f(std::string("Data\\SKSE\\Plugins\\Herzensband\\persona_") + folder + ".txt", std::ios::binary);
			std::string line;
			while (std::getline(f, line)) {
				if (!line.empty() && line.back() == '\r') line.pop_back();
				const auto t = line.find('\t');
				if (t == std::string::npos || line.empty() || line[0] == '#') continue;
				m[line.substr(0, t)].push_back(StripTags(line.substr(t + 1)));
			}
			spdlog::info("persona {}: {} lines", folder, m.size());
			return m.empty() ? nullptr : &m;
		}
	}

	std::string Persona(RE::Actor* a, const std::string& text)
	{
		const char* folder = VoiceFolder(a);
		(void)folder; return text;
		auto tab = PersonaTable(folder);
		if (!tab) return text;
		auto it = tab->find(text);
		if (it == tab->end() || it->second.empty()) return text;
		return it->second[static_cast<size_t>(Rand01() * it->second.size()) % it->second.size()];
	}

	// lip sync for every Heartbound line, any character: the mouth follows the recording itself.
	// per 50 ms: loudness opens the mouth (Aah/BigAah), bright sounds (many zero crossings) spread it (Eee/I),
	// dark ones round it (Oh/OohQ), near-silence between syllables closes it (BMP) - like a speaking face, without .lip files
	struct LipFrame { float open, bright; };
	std::vector<LipFrame> LipTrack(const std::string& path)
	{
		std::vector<LipFrame> out;
		std::ifstream f(path, std::ios::binary);
		if (!f) return out;
		char id[4]; std::uint32_t size = 0;
		f.read(id, 4); f.read(reinterpret_cast<char*>(&size), 4); f.read(id, 4);
		std::uint16_t fmt = 0, ch = 1, bits = 16; std::uint32_t rate = 22050;
		std::vector<std::int16_t> pcm;
		while (f.read(id, 4) && f.read(reinterpret_cast<char*>(&size), 4)) {
			if (!std::memcmp(id, "fmt ", 4)) {
				std::vector<char> b(size); f.read(b.data(), size);
				std::memcpy(&fmt, b.data(), 2); std::memcpy(&ch, b.data() + 2, 2); std::memcpy(&rate, b.data() + 4, 4); std::memcpy(&bits, b.data() + 14, 2);
			} else if (!std::memcmp(id, "data", 4)) {
				if (fmt != 1 || bits != 16 || !ch) return out;
				pcm.resize(size / 2); f.read(reinterpret_cast<char*>(pcm.data()), size);
				break;
			} else f.seekg(size + (size & 1), std::ios::cur);
		}
		const size_t step = static_cast<size_t>(rate / 20) * ch;   // 50 ms
		if (pcm.empty() || !step) return out;
		std::vector<std::pair<float, float>> raw;
		for (size_t i = 0; i + step <= pcm.size(); i += step) {
			double e = 0; int zc = 0;
			for (size_t k = i; k < i + step; k += ch) {
				const float s = pcm[k] / 32768.0f;
				e += s * s;
				if (k >= i + ch && ((pcm[k] < 0) != (pcm[k - ch] < 0))) ++zc;
			}
			const float rms = static_cast<float>(std::sqrt(e / (step / ch)));
			raw.push_back({ rms, zc / static_cast<float>(step / ch) });
		}
		float peak = 0.0001f;
		for (auto& [r, z] : raw) peak = std::max(peak, r);
		for (auto& [r, z] : raw) out.push_back({ std::pow(std::clamp(r / peak, 0.0f, 1.0f), 0.6f), std::clamp(z * 6.0f, 0.0f, 1.0f) });
		return out;
	}

	// the line each person is speaking right now: a new line, or your answer, cuts it off - nobody talks over herself,
	// and a kiss or a scene never starts while her last sentence still plays with moving lips
	namespace
	{
		std::mutex g_speechLock;
		// (1.2.5) with the time the line ends: the game gives a finished sound's number to the next sound it plays (any
		// voice, any effect) - a handle kept past its end would cut off someone else's sound
		struct Speech { RE::BSSoundHandle h; std::chrono::steady_clock::time_point until; };
		std::unordered_map<RE::FormID, Speech> g_speech;
		std::unordered_map<RE::FormID, std::uint32_t> g_lipGen;   // a lip track runs only while its number is current

		std::uint32_t LipGen(RE::FormID id)
		{
			std::scoped_lock l(g_speechLock);
			auto it = g_lipGen.find(id);
			return it == g_lipGen.end() ? 0 : it->second;
		}

		// main thread only: stops what she is saying and closes her mouth
		void CutSpeech(RE::FormID id)
		{
			RE::BSSoundHandle h;
			bool ours = false;
			{
				std::scoped_lock l(g_speechLock);
				++g_lipGen[id];
				if (auto it = g_speech.find(id); it != g_speech.end()) { h = it->second.h; ours = std::chrono::steady_clock::now() < it->second.until; g_speech.erase(it); }
			}
			if (ours && h.IsValid() && h.IsPlaying()) { h.FadeOutAndRelease(120); spdlog::info("voice: line cut off ({:08X})", id); }
			auto a = RE::TESForm::LookupByID<RE::Actor>(id);
			auto fd = a && a->Is3DLoaded() ? a->GetFaceGenAnimationData() : nullptr;
			if (!fd) return;
			RE::BSSpinLockGuard g(fd->lock);
			auto& k = fd->phenomeKeyFrame;
			for (auto p : { RE::BSFaceGenKeyframeMultiple::Aah, RE::BSFaceGenKeyframeMultiple::BigAah, RE::BSFaceGenKeyframeMultiple::Eee,
			                RE::BSFaceGenKeyframeMultiple::OohQ, RE::BSFaceGenKeyframeMultiple::BMP })
				k.SetValue(p, 0.0f);
		}

		// length of a PCM wav from its header
		float WavSeconds(const std::string& path)
		{
			std::ifstream f(path, std::ios::binary);
			if (!f) return 0.0f;
			char id[4]; std::uint32_t size = 0;
			f.read(id, 4); f.read(reinterpret_cast<char*>(&size), 4); f.read(id, 4);
			std::uint32_t byteRate = 0;
			while (f.read(id, 4) && f.read(reinterpret_cast<char*>(&size), 4)) {
				if (!std::memcmp(id, "fmt ", 4)) {
					std::vector<char> b(size); f.read(b.data(), size);
					if (size >= 12) std::memcpy(&byteRate, b.data() + 8, 4);
				} else if (!std::memcmp(id, "data", 4)) return byteRate ? static_cast<float>(size) / byteRate : 0.0f;
				else f.seekg(size + (size & 1), std::ios::cur);
			}
			return 0.0f;
		}
	}

	void StopSpeech(RE::Actor* a)
	{
		if (!a) return;
		const RE::FormID id = a->GetFormID();
		if (auto t = SKSE::GetTaskInterface()) t->AddTask([id] { CutSpeech(id); });
	}

	void LipSyncTrack(RE::FormID id, std::vector<LipFrame> track)
	{
		if (track.empty()) return;
		const std::uint32_t gen = LipGen(id);
		std::thread([id, gen, track = std::move(track)] {
			auto set = [id](float aah, float big, float eee, float ooh, float bmp) {
				SKSE::GetTaskInterface()->AddTask([=] {
					auto a = RE::TESForm::LookupByID<RE::Actor>(id);
					auto fd = a && a->Is3DLoaded() ? a->GetFaceGenAnimationData() : nullptr;
					if (!fd) return;
					RE::BSSpinLockGuard g(fd->lock);
					auto& k = fd->phenomeKeyFrame;
					k.SetValue(RE::BSFaceGenKeyframeMultiple::Aah, aah);
					k.SetValue(RE::BSFaceGenKeyframeMultiple::BigAah, big);
					k.SetValue(RE::BSFaceGenKeyframeMultiple::Eee, eee);
					k.SetValue(RE::BSFaceGenKeyframeMultiple::OohQ, ooh);
					k.SetValue(RE::BSFaceGenKeyframeMultiple::BMP, bmp);
				});
			};
			float prev = 0.0f;
			for (auto& fr : track) {
				if (LipGen(id) != gen) return;   // she was cut off or began a new line: that one moves the lips now
				const float open = prev * 0.35f + fr.open * 0.65f;   // a little smoothing: lips don't snap
				prev = open;
				const float talk = open < 0.08f ? 0.0f : open;
				set(talk * 0.55f, talk > 0.6f ? (talk - 0.6f) * 0.9f : 0.0f, talk * fr.bright * 0.45f, talk * (1.0f - fr.bright) * 0.35f, open < 0.08f ? 0.25f : 0.0f);
				std::this_thread::sleep_for(std::chrono::milliseconds(50));
			}
			if (LipGen(id) == gen) set(0, 0, 0, 0, 0);
		}).detach();
	}

	void LipSync(RE::FormID id, const std::string& path) { LipSyncTrack(id, LipTrack(path)); }

	bool Speaking(RE::Actor* a)
	{
		if (!a) return false;
		std::scoped_lock l(g_speechLock);
		auto it = g_speech.find(a->GetFormID());
		return it != g_speech.end() && std::chrono::steady_clock::now() < it->second.until;
	}

	float Speak(RE::Actor* a, const std::string& text)
	{
		const char* folder = VoiceFolder(a);
		if (!folder) {
			auto npc = a ? a->GetActorBase() : nullptr;
			auto vt = npc ? npc->GetVoiceType() : nullptr;
			spdlog::info("voice: no Heartbound voice for {} (voice type {:08X})", Name(a), vt ? vt->GetFormID() : 0);
			return 0.0f;
		}
		char name[16];
		std::snprintf(name, sizeof(name), "%08x", Fnv1a(text));
		const std::string rel = std::string("Sound\\Voice\\Heartbound\\") + folder + "\\" + name + ".wav";
		if (!std::filesystem::exists("Data\\" + rel)) { spdlog::info("voice: no recording {}", rel); return 0.0f; }   // text only
		const float secs = WavSeconds("Data\\" + rel);
		const RE::FormID id = a->GetFormID();
		auto play = [id, rel, secs] {
			CutSpeech(id);   // a new line replaces the one still playing - never two voices from one mouth
			auto actor = RE::TESForm::LookupByID<RE::Actor>(id);
			auto audio = RE::BSAudioManager::GetSingleton();
			if (!actor || !audio || !actor->Is3DLoaded()) return;
			RE::BSResource::ID rid;
			rid.GenerateFromPath(rel.c_str());
			RE::BSSoundHandle h;
			audio->GetSoundHandleByFile(h, rid, 0x1A, 128);
			if (!h.IsValid()) { spdlog::warn("voice: no handle for {}", rel); return; }
			auto root = actor->Get3D();
			RE::NiAVObject* head = root ? root->GetObjectByName("NPC Head [Head]") : nullptr;
			h.SetPosition(actor->GetPosition());
			if (head || root) h.SetObjectToFollow(head ? head : root);
			h.SetVolume(1.0f);
			const bool ok = h.Play();
			spdlog::info("voice {} -> {}", rel, ok);
			if (ok) {
				{ std::scoped_lock l(g_speechLock); g_speech[id] = { h, std::chrono::steady_clock::now() + std::chrono::milliseconds(static_cast<int>(secs * 1000.0f) + 300) }; }
				LipSync(id, "Data\\" + rel);
			}
		};
		if (auto t = SKSE::GetTaskInterface()) t->AddTask(play);
		else play();
		return secs;
	}

	bool HasRecording(RE::Actor* a, const std::string& text)
	{
		const char* folder = VoiceFolder(a);
		if (!folder) return false;
		char name[16];
		std::snprintf(name, sizeof(name), "%08x", Fnv1a(Persona(a, text)));
		return std::filesystem::exists(std::string("Data\\Sound\\Voice\\Heartbound\\") + folder + "\\" + name + ".wav");
	}

	bool VoicePlaying(RE::Actor* a)
	{
		if (!a) return false;
		std::scoped_lock l(g_speechLock);
		auto it = g_speech.find(a->GetFormID());
		return it != g_speech.end() && it->second.h.IsValid() && it->second.h.IsPlaying();
	}

	// (1.4) Skyrim's own line: the game finds it in "Skyrim - Voices" (the player's language); the mouth track comes
	// with the table (two letters per 50 ms: how open, how bright), as the archive's lip files are not ours to read
	float SpeakGame(RE::Actor* a, const char* folder, const char* file, float secs, const char* mouth, const char* ext)
	{
		if (!a) return 0.0f;
		const std::string rel = std::string("Sound\\Voice\\Skyrim.esm\\") + folder + "\\" + file + ext;
		std::vector<LipFrame> track;
		for (const char* m = mouth; m[0] && m[1]; m += 2) track.push_back({ (m[0] - 'a') / 15.0f, (m[1] - 'a') / 15.0f });
		const RE::FormID id = a->GetFormID();
		auto play = [id, rel, secs, track = std::move(track)]() mutable {
			CutSpeech(id);
			auto actor = RE::TESForm::LookupByID<RE::Actor>(id);
			auto audio = RE::BSAudioManager::GetSingleton();
			if (!actor || !audio || !actor->Is3DLoaded()) return;
			RE::BSResource::ID rid;
			rid.GenerateFromPath(rel.c_str());
			RE::BSSoundHandle h;
			audio->GetSoundHandleByFile(h, rid, 0x1A, 128);
			if (!h.IsValid()) { spdlog::warn("voice: no handle for {}", rel); return; }
			auto root = actor->Get3D();
			RE::NiAVObject* head = root ? root->GetObjectByName("NPC Head [Head]") : nullptr;
			h.SetPosition(actor->GetPosition());
			if (head || root) h.SetObjectToFollow(head ? head : root);
			h.SetVolume(1.0f);
			const bool ok = h.Play();
			spdlog::info("voice (Skyrim) {} -> {}", rel, ok);
			if (ok) {
				{ std::scoped_lock l(g_speechLock); g_speech[id] = { h, std::chrono::steady_clock::now() + std::chrono::milliseconds(static_cast<int>(secs * 1000.0f) + 300) }; }
				LipSyncTrack(id, std::move(track));
			}
		};
		if (auto t = SKSE::GetTaskInterface()) t->AddTask(std::move(play));
		else play();
		return secs;
	}

	// ================================================================== actions
	int Attempt(RE::Actor* a, const std::string& act)
	{
		if (!a) return -1;
		// a dance or a carry needs room around you - in a corner or behind a counter they would go through the furniture
		if (act == "dance" || act == "carry") {
			const float room = UI::FreeRoom(a);
			const float need = act == "dance" ? 120.0f : 90.0f;
			if (room < need) {
				spdlog::info("attempt {} {}: not enough room ({:.0f} < {:.0f})", Name(a), act, room, need);
				Quote(a, act == "dance" ? "I don't think there's enough room to dance here. Let's find a better spot."
				                        : "Here? There's no room - you'd knock everything over. Somewhere with more space.", 2);
				Face(a, "puzzled", 3);
				return 0;
			}
		}
		std::scoped_lock l(g_lock);
		Rel& r = GetRel(a);
		const double now = Now();
		const auto t = GetTraits(a);
		r.lastSeen = now;
		BondCare(a, r, 0.5f);   // attention counts
		LegendeHearStories(a, r, 1.0 / 24.0, false);
		if (act == "date" || act == "dance" || act == "flirt" || act == "carry" || act == "whisper" || act == "dinner" || act == "intimate" || act == "bed") { r.lastNovel = Now(); r.fickleBored = false; }   // (1.1) Fickle: something new   // (1.1) the latest rumours about you (Legende) - at most once an hour

		// initiated by the NPC (already agreed to): only effects
		if (act.starts_with("i_")) {
			const auto what = act.substr(2);
			r.lastInit = now;
			if (what == "hug") { Gain(r.aff, 2); Gain(r.trust, 1); r.hugs++; r.lastHug = now; }
			else if (what == "kiss") { Gain(r.aff, 2); Gain(r.desire, 4); r.kisses++; r.lastKiss = now; }
			else if (what == "sex") { r.lastIntimate = now; }
			else if (what == "gift") { r.lastNpcGift = now; Gain(r.aff, 1); }
			else if (what == "reunion") {
				Gain(r.aff, 4); Gain(r.desire, 6); r.reunionPending = false; r.hugs++;
				BondReunion(a, r, "a", r.awayDays);
				// a lady with her own chambers wants you there tonight - she missed you
				const auto* sp = FindSpecial(a);
				if (sp && sp->invite && InterestAllowed(a) && !g_rdv.active && g_rdv.actor == 0) {
					Quote(a, "Come to my chambers tonight. I want you all to myself - I've waited long enough.", 1);
					ArrangeMeeting(a, false, kRdvHome);
				}
			}
			FriendCare(a, r, act, 1);
			UpdateStage(a, r);
			return 1;
		}

		if (act.starts_with("life_")) {
			const int lr = LifeAttempt(a, r, act.substr(5));
			UpdateStage(a, r);
			return lr;
		}
		const auto ev = Evaluate(a, act);
		if (ev.chance < 0) {
			if (!ev.reason.empty()) Toast(ev.reason, 0);
			return -1;
		}
		const bool ok = Rand01() * 100.0f < static_cast<float>(ev.chance);
		int res = ok ? 1 : 0;

		if (act == "talk") {
			const bool repeat = now - r.lastTalk < 0.12;
			Gain(r.aff, repeat ? 0.5f : std::max(0.8f, 4.0f * (1.0f - r.aff / 140.0f)));
			Gain(r.trust, repeat ? 0.2f : 1.5f);
			r.lastTalk = now;
			Quote(a, Pick(r.stage < kFriend ? Txt::talkNew : Txt::talk));
			Face(a, "smile", 4);
			if (!r.likesKnown && r.aff >= 35 && Rand01() < 0.35f) {
				r.likesKnown = true;
				Toast(Fill(Tf("While you talk, {n} lets slip what {he} likes: {0}.", { Tr(CatName(t.likes)) }), a), 0);
			}
		} else if (act == "compliment") {
			r.lastCompliment = now;
			const bool fresh = r.stage < kFriend;   // (1.2) someone who barely knows you answers like it
			if (ok) { Gain(r.aff, 3); AddSpark(a, r, 0.6f); if (InterestAllowed(a) && !r.friendzoned) Gain(r.desire, 2); Quote(a, Pick(fresh ? Txt::complimentNewOk : Txt::complimentOk), 1); Face(a, "blush", 5); if (InterestAllowed(a)) OslNudge(a, 2.0f, "Heartbound compliment"); }
			else { Add(r.aff, -1); Quote(a, Pick(fresh ? Txt::complimentNewBad : Txt::complimentBad), 2); Face(a, "puzzled", 3); }
		} else if (act == "flirt") {
			r.lastFlirt = now;
			const bool fresh = r.stage < kFriend;
			if (ok) { Gain(r.desire, 7); Gain(r.aff, 2); Quote(a, Pick(fresh ? Txt::flirtNewOk : Txt::flirtOk), 1); Face(a, "blush", 5); OslNudge(a, 5.0f, "Heartbound flirt"); }
			else {
				Add(r.aff, -2); Add(r.desire, -1); r.lastRejected = now; r.flirtFails++;
				OslNudge(a, -3.0f, "Heartbound flirt turned down");
				const float attr = Attraction(a);
				// (1.2) only friends can be "just friends": a stranger simply turns you down
				const float fz = (r.friendzoned || fresh) ? 0.0f : (attr < 45.0f ? 0.25f : 0.08f) * static_cast<float>(r.flirtFails) * (r.aff >= 30 ? 1.0f : 0.4f);
				if (Rand01() < fz) {
					r.friendzoned = true; r.desire = std::min(r.desire, 5.0f);
					static const std::vector<const char*> fzLines = { "You're a dear friend. Let's keep it that way, alright?", "I like you - truly. Just... not like that.",
						"Don't ruin what we have. You're the best friend I've got." };
					Quote(a, Pick(fzLines), 2);
					Toast(Fill("{n} sees you as a friend. Changing that will take time - if it is possible at all.", a), 2);
					Face(a, "puzzled", 4);
				} else {
					Quote(a, Pick(fresh ? Txt::flirtNewBad : Txt::flirtBad), 2); Face(a, "annoyed", 3);
				}
			}
		} else if (act == "hug") {
			if (ok) { Gain(r.aff, 2); Gain(r.trust, 2); r.hugs++; r.lastHug = now; Quote(a, Pick(Txt::hugOk), 1); }
			else { Add(r.aff, -1); Quote(a, Pick(Txt::hugBad), 2); Face(a, "puzzled", 3); }
		} else if (act == "hands" || act == "embrace" || act == "carry") {
			if (ok) {
				Gain(r.aff, act == "hands" ? 2.0f : 3.0f); Gain(r.trust, 2); AddSpark(a, r, 1.0f); r.hugs++; r.lastHug = now;
				static const std::vector<const char*> hl = { "Your hand is warm.", "Don't let go.", "...I like this. Just this." };
				static const std::vector<const char*> el = { "Stay like this a little longer.", "I feel safe with you.", "Mmh. Right where I belong." };
				static const std::vector<const char*> cl = { "Hey! Put me down! ...No, actually, don't.", "My hero. Now don't drop me.", "Ha! Where are you taking me?" };
				Quote(a, Pick(act == "hands" ? hl : act == "embrace" ? el : cl), 1);
			} else {
				Add(r.aff, -1);
				Quote(a, act == "carry" ? (t.pers == kProud || t.pers == kCommanding || t.pers == kDomineering ? "Don't you dare. I can walk on my own." : "Not now. People are watching.") : "Not now...", 2);
				Face(a, "puzzled", 3);
			}
		} else if (act == "kiss") {
			if (ok) { Gain(r.aff, 3); Gain(r.desire, 6); r.kisses++; r.lastKiss = now; Quote(a, Pick(Txt::kissOk), 1); }
			else { Add(r.aff, -3); Add(r.trust, -2); Quote(a, Pick(Txt::kissBad), 2); Face(a, "angry", 3); r.lastRejected = now; }
		} else if (act == "intimate") {
			if (ok) { Quote(a, Pick(Txt::sexOk), 1); r.lastIntimate = now; }
			else { Add(r.aff, -2); Add(r.desire, -3); Quote(a, Pick(Txt::sexBad), 2); Face(a, "annoyed", 3); r.lastRejected = now; }
		} else if (act == "relationship") {
			if (ok) {
				r.stage = kPartner; r.affair = false; Gain(r.aff, 8); Gain(r.trust, 10); SendEvent("HB_Milestone", "partner", 0.0f, a);
				Quote(a, Pick(Txt::relOk), 1);
				Toast(Fill("♥ {n} is now your partner.", a), 4);
			} else { Add(r.aff, -3); Quote(a, Pick(Txt::relBad), 2); }
		} else if (act == "propose") {
			r.lastPropose = now;
			if (ok) { r.stage = kEngaged; Gain(r.aff, 10); Gain(r.trust, 10); SendEvent("HB_Milestone", "engaged", 0.0f, a); Quote(a, Pick(Txt::proposeOk), 1); Toast(Fill("♥ You are now engaged to {n}.", a), 4); }
			else { Add(r.aff, -4); Quote(a, Pick(Txt::proposeBad), 2); }
		} else if (act == "marry_private") {
			r.stage = kMarried; Gain(r.aff, 10); Gain(r.trust, 10); SendEvent("HB_Milestone", "married", 0.0f, a);
			Toast(Fill(IsFemale(a) ? "♥ In a quiet ceremony, you exchanged vows. {n} is now your wife." : "♥ In a quiet ceremony, you exchanged vows. {n} is now your husband.", a), 4);
		} else if (act == "marry_temple") {
			r.templeMarriage = true;
			Toast(Fill("Speak to {n} while wearing an Amulet of Mara – then you can marry at the Temple of Mara in Riften. "
				"(Only works if {his} voice type supports the wedding. Otherwise: a private ceremony.)", a), 0);
		} else if (act == "apologize") {
			if (ok) { Add(r.jeal, -30); Gain(r.trust, 3); r.confrontPending = false; Quote(a, Pick(Txt::apologyOk), 1); Face(a, "sad", 3); }
			else { Add(r.trust, -2); Quote(a, Pick(Txt::apologyBad), 2); Face(a, "sad", 4); }
		} else if (act == "breakup") {
			if (r.aff >= 60.0f) LegendeAct("heart_broken", 1.0f, a);   // (1.1) you left someone who loved you - people talk
			r.stage = kFriend; Add(r.aff, -25); Add(r.trust, -30);
			Toast(Fill("You broke up with {n}.", a), 2);
			Heartbreak(a, r, true);
			UpdateStage(a, r, false);
		} else if (act == "poly_talk") {
			if (ok) { r.polyOverride = 1; Gain(r.trust, 4); Quote(a, "If you don't love me any less… then I can live with it.", 1); }
			else { Add(r.trust, -4); Add(r.jeal, 10); Quote(a, "Share you? Never.", 3); Face(a, "angry", 4); }
		} else if (act == "whisper") {
			if (ok) {
				auto sp = FindSpecial(a);
				Quote(a, sp && sp->invite ? sp->invite : "Tonight. Come to me.", 1);
				Face(a, "blush", 6);
				ArrangeMeeting(a, r.stage < kPartner, kRdvHome);
			} else {
				Quote(a, "Not here. Not now. People are watching.", 2);
				Face(a, "annoyed", 3);
			}
		} else if (act == "dance") {
			if (ok) { Gain(r.aff, 4); AddSpark(a, r, 2.0f); if (InterestAllowed(a) && !r.friendzoned) Gain(r.desire, 3); Quote(a, "I thought you'd never ask.", 1); Face(a, "happy", 6); }
			else { Quote(a, GetTraits(a).pers == kShy ? "Dance? Here? With everyone watching? No, no..." : "My feet hurt. Another time.", 2); }
		} else if (act == "dinner") {
			if (ok) { r.lastDinner = now; Quote(a, "A meal together? I'd love that.", 1); Face(a, "happy", 4); }
			else { Quote(a, "I'm not hungry. Maybe another time.", 2); }
		} else if (act == "date") {
			if (ok) { ArrangeMeeting(a, r.stage < kPartner); }
			else { Quote(a, "Not today… maybe another time.", 2); r.lastRejected = now; }
		} else if (act.starts_with("fr_")) {
			res = FriendApply(a, r, act, ok);
		}
		if (res == 0) {   // (1.2.8) a no stings
			static const std::unordered_map<std::string_view, float> sting = { { "compliment", 1 }, { "flirt", 3 }, { "hug", 2 }, { "hands", 2 },
				{ "embrace", 2 }, { "carry", 2 }, { "kiss", 4 }, { "intimate", 3 }, { "relationship", 6 }, { "propose", 8 }, { "apologize", 4 },
				{ "poly_talk", 3 }, { "dance", 2 }, { "dinner", 2 }, { "date", 3 }, { "whisper", 2 } };
			if (auto s = sting.find(act); s != sting.end()) RejectStress(a, r, s->second, false);
		} else if (res == 1) {   // (1.2.8) ... and a yes is a weight off your shoulders
			if (act == "relationship" || act == "propose") StressFor(-8.0f, "{n} said yes", a);
			else if (act == "marry_private") StressAdd(-15.0f, "your wedding");
			else if (act == "apologize") StressFor(-5.0f, "making up with {n}", a);
		}
		FriendCare(a, r, act, res);
		UpdateStage(a, r);
		spdlog::info("attempt {} {} chance {} -> {} (aff {:.0f} des {:.0f} trust {:.0f} stage {})", Name(a), act, ev.chance, res, r.aff, r.desire, r.trust, r.stage);
		return res;
	}

	void SceneEnded(RE::Actor* a, const std::string& kind)
	{
		if (!a) return;
		std::scoped_lock l(g_lock);
		Rel& r = GetRel(a);
		const double now = Now();
		// (1.2.8) closeness eases stress - unless another mod (OStress) already does it after every OStim scene
		const int sceneMode = Cfg("stressScenes");   // 0 auto, 1 always, 2 never
		if ((kind == "sex" || kind == "cuddle") && sceneMode != 2 && (sceneMode == 1 || !StressBridge())) {
			static double lastScene = -99.0;
			if (now - lastScene > 0.01) {   // a group scene ends once for each person in it: count it once
				lastScene = now;
				const float d = r.stage >= kPartner ? -15.0f : r.stage >= kSmitten ? -10.0f : -6.0f;
				StressFor(kind == "cuddle" ? d * 0.6f : d, r.stage >= kSmitten ? "close to {n}" : "a moment with {n}", a);
			}
		}
		if (kind == "meeting") StressFor(-8.0f, "a date with {n}", a);
		if (kind == "dinner") StressFor(-10.0f, "dinner with {n}", a);
		if (kind == "sex") {
			r.intimate++; r.lastIntimate = now;
			Gain(r.aff, r.stage >= kPartner ? 4 : 6); Gain(r.trust, 3);
			r.desire = std::min(r.desire, 25.0f + GetTraits(a).libido * 0.15f);
			if (r.stage < kSmitten && InterestAllowed(a)) r.affair = true;
			if (Spouse(a)) LegendeAct("affair_married", 1.0f, a);   // (1.1) someone else's wife or husband - people talk
			Face(a, "love", 6);
		} else if (kind == "cuddle") {
			Gain(r.aff, 3); Gain(r.trust, 3); Gain(r.desire, 2); BondCare(a, r, 2);
		} else if (kind == "night") {
			r.nights++; Gain(r.aff, 4); Gain(r.trust, 3); BondCare(a, r, 5); SendEvent("HB_Milestone", "night", 0.0f, a);
			if (r.stage >= kPartner) BondRested();
		} else if (kind == "meeting") {
			r.meetings++; Gain(r.aff, 5); Gain(r.trust, 4);
		} else if (kind == "dinner") {
			r.meetings++; Gain(r.aff, 6); Gain(r.trust, 4); BondCare(a, r, 6); SendEvent("HB_Milestone", "dinner", 0.0f, a);
			if (InterestAllowed(a) && !r.friendzoned) Gain(r.desire, 4);
			AddSpark(a, r, 2.0f);
			static const std::vector<const char*> lines = { "That was lovely. We should do this more often.", "I haven't laughed like that in a long time.",
				"Good food, good company... I could get used to this.", "You know, I didn't expect you to be such good company." };
			Quote(a, Pick(lines), 1);
			Face(a, "happy", 6);
		} else if (kind == "bath") {
			// (1.2.7) Post-Scene Aftercare: {he} stayed with you through the bath afterwards
			// (1.2.9) the closeness counts once a day per person - a bath after every scene is no shortcut
			static std::unordered_map<RE::FormID, double> lastBath;
			auto [it, first] = lastBath.try_emplace(a->GetFormID(), now);   // the first bath always counts (also on the first day of a new game)
			if (first || now - it->second >= 1.0) { it->second = now; Gain(r.aff, 2); Gain(r.trust, 3); BondCare(a, r, 3); }
			r.together += 0.25f; SendEvent("HB_Milestone", "bath", 0.0f, a);
			Face(a, "happy", 5);
		}
		UpdateStage(a, r);
	}

	// (1.2.4) OVirginity Reflowered: Heartbound only reads its "IsVirgin" value (HB_Main, before and after the scene) and
	// never sets it. A first time is a moment of its own: {he} remembers it, and says so after the scene.
	namespace
	{
		const std::vector<const char*> kFirstHis = {
			"That was my first time. I'm glad it was you.", "I always wondered who it would be. I'm glad I waited for you." };
		const std::vector<const char*> kFirstYours = {
			"Your first time... and you chose me. I won't forget that.", "I didn't know it was your first. Thank you for trusting me with it." };
		const std::vector<const char*> kFirstBoth = {
			"First time for both of us. One day we'll laugh about how clumsy we were.", "Neither of us had done that before. I'm glad it was with you." };
		const std::vector<const char*>& FirstPool(int bits) { return bits == 3 ? kFirstBoth : bits == 1 ? kFirstHis : kFirstYours; }
	}

	void FirstTime(RE::Actor* a, int bits, bool speakNow)
	{
		if (!a || a->IsPlayerRef() || (bits & 3) == 0) return;
		std::scoped_lock l(g_lock);
		Rel& r = GetRel(a);
		bits &= 3;
		const int fresh = bits & ~r.firstBits;
		if (!fresh) return;
		r.firstBits = static_cast<std::uint8_t>(r.firstBits | fresh);
		r.firstDay = Now();
		Gain(r.aff, 6); Gain(r.trust, 8);
		Toast(Fill(bits == 3 ? "A first time for both of you - with {n}." : bits == 1 ? "It was {n}'s first time - and {he} chose you." : "Your first time - with {n}.", a), 1);
		spdlog::info("first time with {}: bits {} (now {}), {}", Name(a), bits, r.firstBits, speakNow ? "says it now" : "says it while lingering");
		if (speakNow) { Quote(a, Pick(FirstPool(bits)), 1); Face(a, "love", 6); }
		else r.firstPending = static_cast<std::uint8_t>(bits);
	}

	bool FirstTimeWords(RE::Actor* a)
	{
		if (!a) return false;
		std::scoped_lock l(g_lock);
		Rel* r = FindRel(a->GetFormID());
		if (!r || !r->firstPending) return false;
		const int bits = r->firstPending;
		r->firstPending = 0;
		if (Now() - r->firstDay > 0.1) return false;   // {he} left before saying it - not at some later night
		Quote(a, Pick(FirstPool(bits)), 1);
		Face(a, "love", 6);
		return true;
	}

	// (1.2.5) Fertility Mode Reloaded: Heartbound only listens to its events (HB_Main) and never changes anything there.
	// A child with someone Heartbound knows becomes a moment of its own; a child with someone else costs trust.
	namespace
	{
		// 1/2 joy, 3/4 surprised, 5/6 worried (odd: {he} carries it, even: you do), 7 born, 8 lost,
		// 9 {he} carries someone else's, 10 you have a child with someone else, 11 {he} fathered someone else's
		const std::vector<const char*> kBabyJoyHis = {
			"I'm carrying your child. I wanted you to be the first to know.", "We're going to be parents. I can hardly believe it." };
		const std::vector<const char*> kBabyJoyYours = { "You're with child? Our child? Come here - I've never been so happy." };
		const std::vector<const char*> kBabySurpHis = { "I'm with child. Yours. I don't know whether to laugh or cry - maybe both." };
		const std::vector<const char*> kBabySurpYours = { "A baby? Ours? Give me a moment... Yes. Yes, this is good." };
		const std::vector<const char*> kBabyWorryHis = { "I'm with child... and it's yours. I don't know what we do now." };
		const std::vector<const char*> kBabyWorryYours = { "You're carrying my child? Then we need to talk about what we are to each other." };
		const std::vector<const char*> kBabyBorn = { "Look at our little one. I didn't know I could love anyone this much.", "We made a family, you and I." };
		const std::vector<const char*> kBabyLost = { "I keep thinking about the little one we lost. Stay with me tonight.", "I wanted that child too. I'm so sorry." };
		const std::vector<const char*> kBabyNotYours = { "I should have told you myself... the child isn't yours. I'm sorry." };
		const std::vector<const char*> kBabyNotMine = { "A child - with someone else. I thought we had something. I need time." };
		const std::vector<const char*> kBabyFathered = { "You should hear it from me first... another woman is carrying my child." };
		const std::vector<const char*>* BabyPool(int news)
		{
			switch (news) {
			case 1: return &kBabyJoyHis; case 2: return &kBabyJoyYours; case 3: return &kBabySurpHis; case 4: return &kBabySurpYours;
			case 5: return &kBabyWorryHis; case 6: return &kBabyWorryYours; case 7: return &kBabyBorn; case 8: return &kBabyLost;
			case 9: return &kBabyNotYours; case 10: return &kBabyNotMine; case 11: return &kBabyFathered; default: return nullptr;
			}
		}
		const char* BabyFace(int news) { return news <= 4 || news == 7 ? "love" : news <= 6 ? "puzzled" : news == 8 ? "sad" : news == 10 ? "hurt" : "sad"; }

		// face to face now, or the next time you meet ({he} comes over to tell you)
		void BabyTell(RE::Actor* a, Rel& r, int news)
		{
			if (InReach(a, 300.0f)) { Quote(a, Pick(*BabyPool(news)), news >= 8 ? 2 : 1); Face(a, BabyFace(news), 6); r.babyNews = 0; }
			else r.babyNews = static_cast<std::uint8_t>(news);
		}
	}

	bool BabyWords(RE::Actor* a, Rel& r)
	{
		if (!a || !r.babyNews) return false;
		const int news = r.babyNews;
		r.babyNews = 0;
		Quote(a, Pick(*BabyPool(news)), news >= 8 ? 2 : 1);
		Face(a, BabyFace(news), 6);
		return true;
	}

	void FertilityEvent(RE::Actor* mother, RE::Actor* father, int kind)
	{
		if (HBOff() || !mother || kind < 1 || kind > 4) return;
		std::scoped_lock l(g_lock);
		const double now = Now();
		// a miscarriage or a baby lost in a fight names only the mother: the other parent is whoever Heartbound knows it with
		if (kind == 3 && !father) {
			if (mother->IsPlayerRef()) {
				double best = -1e9;
				for (auto& [id, r] : g_rels)
					if ((r.babyState == 1 || r.babyState == 2) && r.babyWho == 2 && r.babyDay > best)
						if (auto a = RE::TESForm::LookupByID<RE::Actor>(id)) { father = a; best = r.babyDay; }
			} else if (Rel* m = FindRel(mother->GetFormID()); m && (m->babyState == 1 || m->babyState == 2) && m->babyWho == 1)
				father = P();
			if (!father) return;
		}
		const bool pm = mother->IsPlayerRef(), pf = father && father->IsPlayerRef();
		if (pm || pf) {
			RE::Actor* other = pm ? father : mother;
			Rel* rp = other && !other->IsPlayerRef() ? FindRel(other->GetFormID()) : nullptr;
			const bool known = rp && (rp->stage >= kFriend || rp->affair || rp->fwb);
			if (known) {
				Rel& r = *rp;
				const int who = pm ? 2 : 1;
				if (kind == 1) {
					if (r.babyState == 1 && now - r.babyDay < 30.0) return;   // the same child reported again
					r.babyState = 1; r.babyWho = static_cast<std::uint8_t>(who); r.babyDay = now; r.babyCare = now;
					const bool committed = r.stage >= kEngaged, partner = r.stage == kPartner;
					if (committed) { Gain(r.aff, 8); Gain(r.trust, 6); Add(r.content, 10.0f); }
					else if (partner) { Gain(r.aff, 5); Gain(r.trust, 4); Add(r.content, 5.0f); }
					else Gain(r.trust, 2);
					Toast(Fill(who == 1 ? "{n} is expecting your child." : "You are expecting {n}'s child.", other), 1);
					spdlog::info("fertility: {} - a child together ({}, stage {})", Name(other), who == 1 ? "she carries it" : "you carry it", r.stage);
					BabyTell(other, r, (committed ? 1 : partner ? 3 : 5) + (who == 2 ? 1 : 0));
				} else if (kind == 2) {
					if (r.babyState == 2 && now - r.babyBornDay < 1.0) return;
					r.babyState = 2; r.babyBornDay = now;
					if (r.children < 250) ++r.children;
					Gain(r.aff, 10); Gain(r.trust, 10); Add(r.content, 15.0f);
					Toast(Fill("Your child with {n} is born.", other), 4);
					spdlog::info("fertility: {} - your child is born ({} together)", Name(other), r.children);
					BabyTell(other, r, 7);
				} else if (kind == 3) {
					if (r.babyState != 1 && r.babyState != 2) return;
					r.babyState = 3;
					Gain(r.trust, 4); Add(r.content, -5.0f);
					Toast(Fill("You and {n} lost the child you were expecting.", other), 2);
					spdlog::info("fertility: {} - the child was lost", Name(other));
					BabyTell(other, r, 8);
				} else if (r.babyState == 1) r.babyState = 0;   // cleared in Fertility Mode's menu: no words
				return;
			}
			// you are expecting a child with someone who is not your partner: your partners are hurt
			if (kind != 1 || !Cfg("jealousy")) return;
			for (auto& [id, r] : g_rels) {
				if (r.stage < kPartner || r.heartbroken || (other && id == other->GetFormID())) continue;
				auto a = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!a || a->IsDead()) continue;
				Gain(r.trust, -10); Add(r.jeal, 15.0f); Add(r.content, -15.0f); r.lastHurt = now;
				Toast(Fill("{n} has heard about your child with someone else.", a), 3);
				spdlog::info("fertility: {} is hurt - a child of yours with someone else", Name(a));
				BabyTell(a, r, 10);
			}
			return;
		}
		// someone you are with is expecting a child with someone else (or fathered one)
		if (kind != 1) return;
		for (RE::Actor* a : { mother, father }) {
			if (!a) continue;
			Rel* rp = FindRel(a->GetFormID());
			if (!rp || rp->stage < kPartner || rp->heartbroken) continue;
			Rel& r = *rp;
			Gain(r.aff, -5); Add(r.content, -20.0f); Gain(r.trust, -6);
			Toast(Fill(a == mother ? "{n} is expecting a child - and it isn't yours." : "{n} has fathered a child with someone else.", a), 2);
			spdlog::info("fertility: {} - a child with someone else", Name(a));
			BabyTell(a, r, a == mother ? 9 : 11);
		}
	}

	// level 0 flirt, 1 kiss/hug, 2 intimacy. Returns the number of jealous witnesses.
	int ReportIntimacy(RE::Actor* partner, int level)
	{
		if (!Cfg("jealousy") || !partner) return 0;
		std::scoped_lock l(g_lock);
		auto player = P();
		int count = 0;
		std::unordered_set<RE::FormID> told;   // partners who saw it (Legende hears about them as 'seen')
		const float strength = Cfg("jealStrength") == 0 ? 0.55f : (Cfg("jealStrength") == 2 ? 1.6f : 1.0f);
		for (auto a : AI::NearbyActors(2600.0f)) {
			if (a == partner) continue;
			Rel* r = FindRel(a->GetFormID());
			if (!r || r->stage < kSmitten) continue;
			if (r->secret) {
				bool los2 = false;
				if (a->GetPosition().GetDistance(player->GetPosition()) > 900.0f && !a->HasLineOfSight(player, los2)) continue;
				const float hurt = (level == 0 ? 6.0f : level == 1 ? 14.0f : 26.0f) * strength;
				Add(r->jeal, hurt);
				Add(r->desire, hurt * 0.2f);   // it only makes it worse
				r->lastHurt = Now();
				static const std::vector<const char*> pool = {
					"{n} turns away abruptly. Something seems to hurt {him}.", "{n} suddenly finds something very interesting to look at elsewhere.",
					"For a moment, {n} looks at you as if {he} had lost something." };
				Narrate(Pick(pool), a, 2);
				Face(a, "sad", 6);
				++count;
				continue;
			}
			bool los = false;
			const bool sees = a->GetPosition().GetDistance(player->GetPosition()) < 700.0f || a->HasLineOfSight(player, los);
			if (!sees) continue;
			Rel* pr = FindRel(partner->GetFormID());
			const bool tolerant = AcceptsOthers(a, *r);
			if (tolerant && (level < 2 || (pr && pr->stage >= kPartner))) continue;
			float amount = (level == 0 ? 7.0f : level == 1 ? 16.0f : 32.0f) * strength;
			if (tolerant) amount *= 0.35f;
			if (r->stage >= kPartner) amount *= 1.3f;
			const auto t = GetTraits(a);
			if (t.pers == kDevoted) amount *= 1.4f;
			if (t.pers == kPassionate) amount *= 1.15f;
			if (t.pers == kDomineering) amount *= 1.5f;   // (1.1) you are hers - and only hers
			Add(r->jeal, amount);
			Add(r->aff, -amount * 0.35f);
			Add(r->trust, -amount * 0.3f);
			r->lastHurt = Now();
			if (r->jeal >= 55) r->confrontPending = true;
			Toast(Fill(Pick(Txt::jealous), a), 3);
			Face(a, r->jeal >= 50 ? "angry" : "sad", 6);
			++count;
			if (r->stage >= kPartner && !tolerant && level >= 1) { LegendeInfidelity(a, partner, true); told.insert(a->GetFormID()); }
			UpdateStage(a, *r);
		}
		// unseen: intimacy with someone else while you have a partner who does not share you
		if (level >= 2) {
			for (auto& [id, r] : g_rels) {
				if (id == partner->GetFormID() || r.stage < kPartner || told.contains(id)) continue;
				auto a = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!a || a->IsDead() || AcceptsOthers(a, r)) continue;   // she shares you: no betrayal
				LegendeInfidelity(a, partner, false);
			}
		}
		return count;
	}

	// another mod (Legende) saw her partner betray her - SexLab scenes, or anything Heartbound does not watch itself
	void AddJealousy(RE::Actor* a, float amount)
	{
		if (!a || HBOff() || !Cfg("jealousy") || amount <= 0.0f) return;   // (1.1) switched off: other mods (Legende) reach nothing
		std::scoped_lock l(g_lock);
		Rel* r = FindRel(a->GetFormID());
		if (!r || r->stage < kSmitten) return;
		amount = std::min(amount, 60.0f);
		if (GetTraits(a).pers == kClingy) amount = std::min(60.0f, amount * 1.4f);   // (1.1) {he} is afraid of losing you
		if (GetTraits(a).pers == kGuilt) amount = std::min(60.0f, amount * 1.2f);
		if (GetTraits(a).pers == kAloof) amount *= 0.6f;   // (1.1) {he} trusts you - or hides it well
		Add(r->jeal, amount);
		Add(r->aff, -amount * 0.35f);
		Add(r->trust, -amount * 0.3f);
		r->lastHurt = Now();
		if (r->jeal >= 55) r->confrontPending = true;
		spdlog::info("jealousy from outside: {} +{:.0f} -> {:.0f}", Name(a), amount, r->jeal);
		Toast(Fill(Pick(Txt::jealous), a), 3);
		Face(a, r->jeal >= 50 ? "angry" : "sad", 6);
		UpdateStage(a, *r);
	}

	// ================================================================== gifts
	static int GiftCategory(RE::TESForm* f)
	{
		if (!f) return kCatOther;
		if (HasKw(f, "VendorItemJewelry") || HasKw(f, "VendorItemGem") || HasKw(f, "ArmorJewelry")) return kCatJewelry;
		if (HasKw(f, "VendorItemIngredient")) return kCatFlowers;
		if (HasKw(f, "VendorItemFood") || HasKw(f, "VendorItemFoodRaw")) return kCatFood;
		if (HasKw(f, "VendorItemBook") || HasKw(f, "VendorItemSpellTome") || HasKw(f, "VendorItemRecipe") || f->Is(RE::FormType::Book)) return kCatBooks;
		if (HasKw(f, "VendorItemClothing")) return kCatClothes;
		if (HasKw(f, "VendorItemWeapon") || HasKw(f, "VendorItemArmor") || f->IsWeapon()) return kCatWeapons;
		if (HasKw(f, "VendorItemPotion")) return kCatPotions;
		return kCatOther;
	}

	// ---- drink: Heartbound's own. Who buys whom a drink, what the alcohol does, the animations (OAR, keyworded ability).
	namespace
	{
		std::unordered_map<RE::FormID, RE::FormID> pendingDrink;   // she got a drink as a gift: she drinks it when the gift menu closes
	}

	// ---- Stress and Fear (if installed): love lowers your stress, heartache raises it. Its global Stress_Total
	// (Stress and Fear.esp 0x801, 0..100) is the whole interface; Stress_Enabled 0x8A5 switches it off.
	float StressLevel()
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		auto g = dh ? dh->LookupForm<RE::TESGlobal>(0x801, "Stress and Fear.esp") : nullptr;
		return g ? g->value : -1.0f;
	}

	void StressAdd(float delta, const char* why)
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		if (!dh || !Cfg("stress")) return;
		auto total = dh->LookupForm<RE::TESGlobal>(0x801, "Stress and Fear.esp");
		auto on = dh->LookupForm<RE::TESGlobal>(0x8A5, "Stress and Fear.esp");
		if (!total || (on && on->value <= 0.0f)) return;
		const float before = total->value;
		total->value = std::clamp(before + delta, 0.0f, 100.0f);
		spdlog::info("stress {:.0f} -> {:.0f} ({})", before, total->value, why);
		if (std::abs(total->value - before) >= 4.0f)
			Toast(Tf(delta < 0 ? "Your stress eases: {0}" : "Your stress rises: {0}", { Tr(why) }), delta < 0 ? 1 : 0);
	}

	// (1.2.8) the reason in the player's language first, then the name filled in
	void StressFor(float delta, const char* key, RE::Actor* a) { StressAdd(delta, Fill(Tr(key), a).c_str()); }

	// (1.2.8) a mod that already eases stress in OStim scenes: OStress (after every scene) or OStim On Demand's optional
	// "Stress Relief" (OODSR.esp, at every climax). Then Heartbound leaves scenes to it.
	bool StressBridge()
	{
		static int known = -1;
		if (known < 0) {
			auto dh = RE::TESDataHandler::GetSingleton();
			known = 0;
			std::string found;
			for (auto n : { "OStress.esp", "OStress.esl", "OODSR.esp", "OODSR.esl" })
				if (dh && (dh->LookupLoadedModByName(n) || dh->LookupLoadedLightModByName(n))) { known = 1; found += found.empty() ? n : std::string(", ") + n; }
			spdlog::info("stress in OStim scenes: {}", known ? found + " found - Heartbound leaves scenes to it" : std::string("no other mod found"));
		}
		return known == 1;
	}

	// (1.2.8) a no stings - more from someone you love; turning down someone who cares for you weighs too.
	// Several within an hour count half, so a string of refusals does not pile up.
	void RejectStress(RE::Actor* a, const Rel& r, float base, bool byYou)
	{
		static double last = -99.0;
		const double now = Now();
		float d = base;
		if (byYou) d *= 0.5f + std::clamp(r.aff, 0.0f, 100.0f) / 100.0f;
		else d *= r.stage >= kPartner ? 1.5f : r.stage >= kSmitten ? 1.2f : 1.0f;
		if (now - last < 1.0 / 24.0) d *= 0.5f;
		last = now;
		StressFor(d, byYou ? "turning {n} down" : "{n} turned you down", a);
	}

	// how drunk someone is: the ability Heartbound gave them (Herzensband.esp 0x957..0x959) - it is also the saved state
	// the spray: our spell, but its model and sound are Animated Inebriation's own loose files (installed separately, its plugin off).
	// Only if both are really on disk - otherwise none, and throwing up goes on without it.
	RE::SpellItem* VomitSprayFor(RE::Actor* a)
	{
		static int have = -1;
		if (have < 0) {
			wchar_t exe[MAX_PATH]{};
			GetModuleFileNameW(nullptr, exe, MAX_PATH);
			const auto data = std::filesystem::path(exe).parent_path() / "Data";
			std::error_code ec;
			have = std::filesystem::exists(data / "meshes" / "Magic01" / "Vomitsprayprojectile01.nif", ec) &&
			       std::filesystem::exists(data / "Sound" / "fx" / "Animated Inebriation.esp" / "npc" / "human" / "vomit" / "female choke-vomit.wav", ec) ? 1 : 0;
			spdlog::info("vomit spray: Animated Inebriation's model and sound {}", have ? "found" : "missing - no spray");
		}
		if (!have || !a) return nullptr;
		const bool female = a->GetActorBase() && a->GetActorBase()->GetSex() == RE::SEX::kFemale;
		auto dh = RE::TESDataHandler::GetSingleton();
		return dh ? dh->LookupForm<RE::SpellItem>(female ? 0x968 : 0x969, "Herzensband.esp") : nullptr;
	}

	namespace
	{
		RE::SpellItem* DrunkSpell(int lvl)
		{
			static RE::SpellItem* sp[3] = { nullptr, nullptr, nullptr };
			static bool looked = false;
			if (!looked) {
				looked = true;
				if (auto dh = RE::TESDataHandler::GetSingleton())
					for (int i = 0; i < 3; ++i) sp[i] = dh->LookupForm<RE::SpellItem>(0x957 + i, "Herzensband.esp");
			}
			return lvl >= 1 && lvl <= 3 ? sp[lvl - 1] : nullptr;
		}
		struct Tipsy { float drinks = 0; double last = 0; double since = 0; };
		std::unordered_map<RE::FormID, Tipsy> g_drunk;
		std::mutex g_drunkLock;

		// how much someone can take: Nords and Orcs more, the ones who can't hold their drink much less
		float Tolerance(RE::Actor* a)
		{
			if (a->IsPlayerRef()) return 1.0f;
			if (DrunkNature(a) == 4) return 0.6f;
			if (auto r = a->GetRace()) {
				const auto id = r->GetFormID();
				if (id == 0x13746 || id == 0x88794 || id == 0x13747 || id == 0xA82B9) return 1.35f;   // Nord, Orc (+ vampire)
			}
			return 1.0f;
		}

		// one drink is nothing: tipsy after ~2, drunk after ~4, blind drunk after ~6 (Fable's stages)
		int LevelFor(RE::Actor* a, float drinks)
		{
			const float t = Tolerance(a);
			return drinks >= 6 * t ? 3 : drinks >= 4 * t ? 2 : drinks >= 2 * t ? 1 : 0;
		}

		RE::SpellItem* VomitSpell()
		{
			static RE::SpellItem* sp = nullptr;
			static bool looked = false;
			if (!looked) { looked = true; if (auto dh = RE::TESDataHandler::GetSingleton()) sp = dh->LookupForm<RE::SpellItem>(0x95C, "Herzensband.esp"); }
			return sp;
		}

		// how many of the spray's flame projectiles are around her right now
		int SprayCount(RE::Actor* x, RE::SpellItem* sp)
		{
			RE::BGSProjectile* base = nullptr;
			if (sp && !sp->effects.empty() && sp->effects[0]->baseEffect) base = sp->effects[0]->baseEffect->data.projectileBase;
			int n = 0;
			if (auto tes = RE::TES::GetSingleton(); tes && base)
				tes->ForEachReferenceInRange(x, 600.0f, [&](RE::TESObjectREFR* r) {
					if (r && r->GetBaseObject() == base) ++n;
					return RE::BSContainer::ForEachResult::kContinue;
				});
			return n;
		}

		// cast the spray and check it really came: the instant caster (what a Papyrus Cast uses) works for NPCs, for the player
		// it gives no projectile; if a source gives nothing, the next is tried. Logged, so the test sees which one worked.
		void SprayFrom(RE::Actor* x, RE::SpellItem* sp, int attempt)
		{
			static const RE::MagicSystem::CastingSource src[] = { RE::MagicSystem::CastingSource::kInstant,
				RE::MagicSystem::CastingSource::kOther, RE::MagicSystem::CastingSource::kRightHand, RE::MagicSystem::CastingSource::kLeftHand };
			if (auto caster = x->GetMagicCaster(src[attempt]))
				caster->CastSpellImmediate(sp, false, nullptr, 1.0f, false, 0.0f, x);
			const RE::FormID id = x->GetFormID();
			std::thread([id, sp, attempt] {
				std::this_thread::sleep_for(std::chrono::milliseconds(300));
				SKSE::GetTaskInterface()->AddTask([id, sp, attempt] {
					auto y = RE::TESForm::LookupByID<RE::Actor>(id);
					if (!y) return;
					const int n = SprayCount(y, sp);
					spdlog::info("vomit spray: {} source {} -> {} projectiles", Name(y), attempt, n);
					if (n == 0 && attempt < 3) SprayFrom(y, sp, attempt + 1);
					else if (y->IsPlayerRef()) SendEvent("HB_Initiative", "vomit_hold", 0, y);
				});
			}).detach();
		}

		// too much: throwing up (Animated Inebriation's clip via OAR while the short ability is on)
		void Vomit(RE::Actor* a)
		{
			auto sp = VomitSpell();
			if (!a || !sp || a->HasSpell(sp) || a->IsInCombat()) return;
			if (a->AsActorState() && a->AsActorState()->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal) return;
			a->AddSpell(sp);
			spdlog::info("drink: {} throws up", Name(a));
			SendEvent("HB_Initiative", "vomit_start", 7.0f, a);   // like Animated Inebriation: back to the base idle (OAR swaps it), held in place
			// the spray 2 s later, cast here (a Papyrus wait can take 9 s while the player's scripts are busy - 17.12.). Like the
			// the player's spray comes from the "other" caster, which works with the controls off as well.
			{
				const RE::FormID sid = a->GetFormID();
				const bool you = a->IsPlayerRef();
				std::thread([sid, you] {
					// the player: soon, while the pose still stands - the controls must stay free until the spray is out
					std::this_thread::sleep_for(std::chrono::milliseconds(you ? 600 : 2000));
					SKSE::GetTaskInterface()->AddTask([sid] {
						auto x = RE::TESForm::LookupByID<RE::Actor>(sid);
						auto vs = VomitSpell();
						if (!x || !vs || !x->HasSpell(vs)) return;   // over already
						if (auto sp = VomitSprayFor(x)) {
							SprayFrom(x, sp, x->IsPlayerRef() ? 1 : 0);   // the player: the instant caster gives no projectile (measured 17.12.)
						}
					});
				}).detach();
			}
			if (a->IsPlayerRef()) Toast("Your stomach turns...", 2);
			else Quote(a, std::rand() % 2 ? "Oh no... ugh..." : "I think... I need some air...", 2);
			const RE::FormID id = a->GetFormID();
			std::thread([id] {
				std::this_thread::sleep_for(std::chrono::seconds(7));
				SKSE::GetTaskInterface()->AddTask([id] {
					if (auto x = RE::TESForm::LookupByID<RE::Actor>(id)) {
						if (auto s = VomitSpell()) x->RemoveSpell(s);
						SendEvent("HB_Initiative", "vomit_end", 0, x);
					}
				});
			}).detach();
		}

		void ApplyLevel(RE::Actor* a, int lvl)
		{
			for (int i = 1; i <= 3; ++i) {
				auto sp = DrunkSpell(i);
				if (!sp) continue;
				const bool has = a->HasSpell(sp);
				if (i == lvl && !has) a->AddSpell(sp);
				else if (i != lvl && has) a->RemoveSpell(sp);
			}
		}

		void DrunkReaction(RE::Actor* a, int lvl)
		{
			if (a->IsPlayerRef()) {
				static const char* t[] = { "", "You feel tipsy. Everyone looks a little better.", "You're drunk. The room sways.", "You can barely stand." };
				Toast(t[lvl], 1);
				return;
			}
			if (lvl < 2) return;
			static const char* lines[5][2] = {
				{ "Ha! Another round, I say! On... on someone!", "I love this song! Is there a song? There should be a song!" },
				{ "Has anyone ever told you... you have lovely eyes?", "Come closer... I don't bite. Much." },
				{ "I had dreams once, you know. Big ones...", "Nobody ever... nobody ever really sees me..." },
				{ "What are you looking at?", "Say that again. Go on. I dare you." },
				{ "Oh... oh, the floor is moving...", "I'm fine. I'm fine! ...Where's my chair?" } };
			Quote(a, lines[std::clamp(DrunkNature(a), 0, 4)][lvl - 2], 2);
		}
	}

	int DrunkLevel(RE::Actor* a)
	{
		if (!a) return 0;
		for (int i = 3; i >= 1; --i)
			if (auto sp = DrunkSpell(i); sp && a->HasSpell(sp)) return i;
		return 0;
	}

	int DrinkStrength(RE::TESForm* f)
	{
		std::string n = f ? f->GetName() : "";
		std::ranges::transform(n, n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		for (const char* k : { "brandy", "sujamma", "flin", "shein", "cyrodilic", "firebrand", "emberbrand", "rum", "whiskey", "matze", "mazte" })
			if (n.find(k) != std::string::npos) return 2;   // spirits hit harder
		return 1;
	}

	// someone drinks: in the inn, from your pack, a round you bought
	void Drink(RE::Actor* a, RE::TESForm* drink)
	{
		if (!a || a->IsDead() || !DrunkSpell(1)) return;
		if (!Cfg("drunk")) {   // switched off: whoever is still drunk sobers up, nobody gets drunk again
			if (DrunkLevel(a) > 0) ApplyLevel(a, 0);
			return;
		}
		const int before = DrunkLevel(a);
		int after = 0;
		bool vomit = false;
		{
			std::scoped_lock l(g_drunkLock);
			auto [it, fresh] = g_drunk.try_emplace(a->GetFormID());
			if (fresh) it->second.last = it->second.since = Now();
			if (fresh) it->second.drinks = before * 2.0f * Tolerance(a);
			it->second.drinks = std::min(9.0f * Tolerance(a), it->second.drinks + static_cast<float>(DrinkStrength(drink)));
			after = LevelFor(a, it->second.drinks);
			if (it->second.drinks >= 7.5f * Tolerance(a)) vomit = true;   // far past blind drunk
		}
		ApplyLevel(a, after);
		spdlog::info("drink: {} drinks {} -> level {} (was {})", Name(a), drink ? drink->GetName() : "?", after, before);
		if (after > before) DrunkReaction(a, after);
		if (vomit) {
			const RE::FormID id = a->GetFormID();
			std::thread([id] { std::this_thread::sleep_for(std::chrono::seconds(4)); SKSE::GetTaskInterface()->AddTask([id] { Vomit(RE::TESForm::LookupByID<RE::Actor>(id)); }); }).detach();
		}
	}

	// it wears off: you ~1 drink an hour, others ~1 level every 1.5 hours; a fight or death sobers at once
	void DrinkTick()
	{
		const double now = Now();
		std::vector<std::pair<RE::FormID, int>> apply;
		std::vector<RE::FormID> vomiters;
		{
			std::scoped_lock l(g_drunkLock);
			// drunk from an earlier session (the ability is saved): pick them up again
			std::vector<RE::Actor*> around = AI::NearbyActors(4000.0f);
			around.push_back(P());
			for (auto x : around)
				if (x && !g_drunk.contains(x->GetFormID()))
					if (const int lv = DrunkLevel(x); lv > 0) g_drunk[x->GetFormID()] = { lv * 2.0f * Tolerance(x), now, now };
			for (auto it = g_drunk.begin(); it != g_drunk.end();) {
				auto a = RE::TESForm::LookupByID<RE::Actor>(it->first);
				if (!a) { it = g_drunk.erase(it); continue; }
				const double hours = std::max(0.0, (now - it->second.last) * 24.0);   // an older save loaded: time never runs backwards here
				it->second.last = now;
				it->second.drinks -= static_cast<float>(hours);   // about a drink an hour
				if (a->IsDead() || (!a->IsPlayerRef() && a->IsInCombat())) it->second.drinks = 0;
				if (now - it->second.since > 0.5 || now < it->second.since) it->second.drinks = 0;   // hard stop: 12 game hours, whatever happened
				const int lv = it->second.drinks > 0 ? LevelFor(a, it->second.drinks) : 0;
				if (lv == 3 && std::rand() % 40 == 0) vomiters.push_back(it->first);   // now and then, blind drunk
				apply.emplace_back(it->first, lv);
				if (it->second.drinks <= 0) it = g_drunk.erase(it); else ++it;
			}
		}
		for (auto [id, lv] : apply)
			if (auto a = RE::TESForm::LookupByID<RE::Actor>(id); a && DrunkLevel(a) != lv) {
				ApplyLevel(a, lv);
				if (a->IsPlayerRef() && lv == 0) Toast("You're sober again.", 1);
			}
		for (auto id : vomiters) Vomit(RE::TESForm::LookupByID<RE::Actor>(id));
	}

	namespace
	{
		struct DrinkSink : RE::BSTEventSink<RE::TESEquipEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* e, RE::BSTEventSource<RE::TESEquipEvent>*) override
			{
				if (!e || !e->equipped || !e->actor) return RE::BSEventNotifyControl::kContinue;
				auto f = RE::TESForm::LookupByID(e->baseObject);
				if (!IsAlcoholDrink(f)) return RE::BSEventNotifyControl::kContinue;
				const RE::FormID aid = e->actor->GetFormID(), fid = e->baseObject;
				SKSE::GetTaskInterface()->AddTask([aid, fid] { Drink(RE::TESForm::LookupByID<RE::Actor>(aid), RE::TESForm::LookupByID(fid)); });
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	void ResetDrinks()
	{
		std::scoped_lock l(g_drunkLock);
		g_drunk.clear();   // after loading: picked up again from the saved ability, with fresh times
	}

	void RegisterDrinkSink()
	{
		static DrinkSink sink;
		if (auto src = RE::ScriptEventSourceHolder::GetSingleton()) src->AddEventSink<RE::TESEquipEvent>(&sink);
	}

	// what drink does to her - her own nature, fixed for her: 0 merry, 1 amorous, 2 maudlin, 3 mean, 4 can't hold it
	int DrunkNature(RE::Actor* a)
	{
		if (!a) return 0;
		const auto t = GetTraits(a);
		const std::uint32_t h = (a->GetFormID() * 2654435761u) >> 7;
		if (t.pers == kPassionate || t.pers == kPlayful) return h % 3 == 0 ? 0 : 1;
		if (t.pers == kShy) return h % 2 ? 4 : 1;           // the shy ones loosen up - or fall over
		if (t.pers == kProud) return h % 3 == 0 ? 3 : 0;
		return static_cast<int>(h % 5);
	}

	const char* DrunkNatureName(int n)
	{
		static const char* names[] = { "merry drunk", "amorous drunk", "maudlin drunk", "mean drunk", "can't hold drink" };
		return names[std::clamp(n, 0, 4)];
	}

	bool IsAlcoholDrink(RE::TESForm* f)
	{
		auto al = f ? f->As<RE::AlchemyItem>() : nullptr;
		if (!al || !al->IsFood()) return false;
		std::string n = al->GetName();
		std::ranges::transform(n, n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		for (const char* k : { "mead", "ale", "wine", "brandy", "sujamma", "flin", "shein", "matze", "mazte", "rum", "whiskey", "beer", "cyrodilic", "firebrand", "alto", "emberbrand", "argonian bloodwine" })
			if (n.find(k) != std::string::npos) return true;
		return false;
	}

	void GiveDrink(RE::Actor* giver, RE::Actor* receiver, RE::FormID drink)
	{
		if (!giver || !receiver) return;
		spdlog::info("drink: {} buys {} {:08X}", Name(giver), Name(receiver), drink);
		Drink(receiver, RE::TESForm::LookupByID(drink));
		if (giver->IsPlayerRef() && !receiver->IsPlayerRef()) {   // Legende counts your generosity (reputation only), LegendeAPI kGiveDrink
			struct { std::uint32_t giver, receiver, drink; } msg{ giver->GetFormID(), receiver->GetFormID(), drink };
			SKSE::GetMessagingInterface()->Dispatch(0x4C474444, &msg, sizeof(msg), "LegendeCore");
		}
	}

	RE::AlchemyItem* TavernDrink()
	{
		static std::vector<RE::AlchemyItem*> drinks;
		if (drinks.empty())
			if (auto dh = RE::TESDataHandler::GetSingleton())
				for (auto al : dh->GetFormArray<RE::AlchemyItem>()) {
					if (!al || (al->GetFormID() >> 24) != 0) continue;   // Skyrim.esm only: plain tavern drinks
					const std::string n = al->GetName();
					if (n == "Nord Mead" || n == "Honningbrew Mead" || n == "Black-Briar Mead" || n == "Ale" || n == "Alto Wine" || n == "Wine" || n == "Spiced Wine") drinks.push_back(al);
				}
		return drinks.empty() ? nullptr : drinks[std::rand() % drinks.size()];
	}

	void GiftItem(RE::Actor* a, RE::TESForm* item, int count)
	{
		if (!a || !item || count <= 0) return;
		if (IsAlcoholDrink(item)) pendingDrink[a->GetFormID()] = item->GetFormID();
		std::scoped_lock l(g_lock);
		Rel& r = GetRel(a);
		const auto t = GetTraits(a);
		const int cat = GiftCategory(item);
		// (1.2) the same thing again within a day: {he} notices - it counts for nothing (every item has its own cooldown)
		{
			const double now = Now();
			const std::uint32_t fid = item->GetFormID();
			int slot = -1, oldest = 0;
			for (int i = 0; i < 8; ++i) {
				if (r.recentGift[i] == fid) { slot = i; break; }
				if (r.recentGiftAt[i] < r.recentGiftAt[oldest]) oldest = i;
			}
			const bool repeat = slot >= 0 && now - r.recentGiftAt[slot] < kGiftCooldownDays;
			if (slot < 0) slot = oldest;
			r.recentGift[slot] = fid;
			r.recentGiftAt[slot] = now;   // giving it again restarts the wait
			r.giftCountRun += count;
			if (repeat) {
				spdlog::info("gift {} again too soon: {} - no effect", Name(a), GameStr(item->GetName()));
				return;
			}
			r.giftFreshRun += count;
		}
		float value = static_cast<float>(std::max(1, item->GetGoldValue())) * static_cast<float>(count);
		if (item->GetFormID() == 0xF) value = static_cast<float>(count) * (t.pers == kProud || t.pers == kCommanding || t.pers == kDomineering ? 0.1f : 0.5f);   // gold
		float mult = 1.0f;
		if (cat == t.likes) mult = 2.2f;
		else if (cat == t.dislikes) mult = 0.3f;
		if (t.pers == kRomantic) mult *= 1.15f;
		r.giftValueRun += value * mult;
		if (cat == t.likes) r.giftBestCat = cat;
		else if (r.giftBestCat < 0) r.giftBestCat = (cat == t.dislikes ? 100 : cat);
		if (auto kf = item->As<RE::BGSKeywordForm>(); kf && kf->HasKeywordString("HB_RomanticGift")) r.giftSpecial = item->GetFormID();
	}

	// Fable-style romantic gifts: they say more than gold ever could - to the right person
	static void RomanticGift(RE::Actor* a, Rel& r, const Traits& t, float dimin)
	{
		auto item = RE::TESForm::LookupByID(r.giftSpecial);
		r.giftSpecial = 0;
		if (!item) return;
		const std::string ed = item->GetFormEditorID() ? item->GetFormEditorID() : "";
		const std::string name = GameStr(item->GetName());
		const bool open = InterestAllowed(a) && !r.friendzoned && !r.movedOn && !r.heartbroken;
		if (!open) {
			Quote(a, r.friendzoned ? "That's... sweet. But you know we're just friends, right?" : "That's very... forward of you. I don't know what to say.", 2);
			Face(a, "puzzled", 4);
			return;
		}
		float bonus = ((t.pers == kRomantic || t.pers == kInfatuated || t.pers == kShy) ? 1.5f : (t.pers == kProud ? 0.7f : 1.0f)) * dimin;   // (1.2) many gifts a day: less each time
		const char* line = "For me? You're sweet.";
		const auto id = item->GetLocalFormID();
		if (id == 0x810) line = "A rose? In Skyrim? Where did you even... Thank you.";
		else if (id == 0x811) line = "Honey pralines! You remembered I have a sweet tooth.";
		else if (id == 0x812) { line = "You wrote this? For me? I... I'll read it tonight. Alone."; bonus *= 1.3f; }
		else if (id == 0x814) line = "A locket... I'll keep you close to my heart. Always.";
		else if (id == 0x813) {
			if (r.stage >= kPartner) { line = "Is this... what I think it is? Oh, gods. Yes. Yes, a thousand times."; bonus *= 1.6f; Gain(r.trust, 6); }
			else { line = "A ring? We're not... I mean... I'll keep it. For now."; }
		}
		Gain(r.desire, 4.0f * bonus);
		Gain(r.aff, 3.0f * bonus);
		AddSpark(a, r, 3.0f * bonus);
		Quote(a, line, 1);
		Face(a, "love", 6);
		spdlog::info("romantic gift {} '{}' ({}) bonus {:.1f}", Name(a), name, ed, bonus);
	}

	void GiftDone(RE::Actor* a)
	{
		if (!a) return;
		std::scoped_lock l(g_lock);
		Rel& r = GetRel(a);
		const auto t = GetTraits(a);
		if (r.giftCountRun <= 0) { r.giftValueRun = 0; r.giftBestCat = -1; r.giftFreshRun = 0; return; }
		if (r.giftFreshRun <= 0) {   // (1.2) only things {he} just got from you: no effect
			Quote(a, Pick(Txt::giftAgain), 2);
			Face(a, "puzzled", 3);
			spdlog::info("gift {}: only repeats - no effect", Name(a));
			r.giftValueRun = 0; r.giftCountRun = 0; r.giftBestCat = -1; r.giftSpecial = 0;
			pendingDrink.erase(a->GetFormID());
			return;
		}
		r.giftFreshRun = 0;
		if (r.giftDay != Today()) { r.giftDay = Today(); r.giftsToday = 0; }
		const float dimin = 1.0f / (1.0f + r.giftsToday * 0.7f);
		const float pts = std::min(22.0f, (2.0f + std::sqrt(r.giftValueRun) * 0.55f) * dimin);
		const bool loved = r.giftBestCat == t.likes;
		AddSpark(a, r, loved ? 2.0f : 0.6f);
		const bool disliked = r.giftBestCat == 100;
		const bool special = r.giftSpecial != 0 || pendingDrink.contains(a->GetFormID());   // the romantic gift speaks for itself; a drink gets a toast, not "how beautiful"
		if (t.pers == kDomineering && !special && r.giftValueRun < 60.0f) { Add(r.aff, -1); Quote(a, Pick(std::vector<const char*>{ "This? You thought this was worthy of me?", "Cheap. Try again.", "I've had better from beggars." }), 2); Face(a, "disgust", 4); }
		else if (disliked && !loved && !special) { Gain(r.aff, pts * 0.3f); Quote(a, Pick(Txt::giftMeh), 2); Face(a, "puzzled", 3); }
		else { Gain(r.aff, pts); if (loved) { Gain(r.desire, 3.0f * dimin); if (!special) { Quote(a, Pick(Txt::giftLove), 1); Face(a, "love", 5); } } else if (!special) { Quote(a, Pick(Txt::giftGood), 1); Face(a, "smile", 4); } }
		if (loved && !r.likesKnown) { r.likesKnown = true; Toast(Fill(Tf("Now you know what {n} loves: {0}.", { Tr(CatName(t.likes)) }), a), 0); }
		if (r.jeal > 0) Add(r.jeal, -std::min(15.0f, pts));
		if (loved || r.giftSpecial) SendEvent("HB_Milestone", "gift", 0.0f, a);   // (1.2.7) Afterglow: a gift that touched {him}
		if (r.giftSpecial) RomanticGift(a, r, t, dimin);
		BondGift(a, r, r.giftBestCat, loved);
		r.giftsToday++; r.gifts++; r.lastGift = Now();
		FriendCare(a, r, "gift", 1);
		spdlog::info("gift {} value {:.0f} pts {:.1f} loved {}", Name(a), r.giftValueRun, pts, loved);
		r.giftValueRun = 0; r.giftCountRun = 0; r.giftBestCat = -1;
		UpdateStage(a, r);
		// you bought her a drink: she takes a sip right away (Legende makes it count)
		if (auto it = pendingDrink.find(a->GetFormID()); it != pendingDrink.end()) {
			const RE::FormID d = it->second;
			pendingDrink.erase(it);
			if (auto item = RE::TESForm::LookupByID<RE::TESBoundObject>(d)) a->RemoveItem(item, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			Quote(a, Pick(std::vector<const char*>{ "Cheers! To you.", IsFemale(a) ? "Mmm. You know how to treat a lady." : "Mmm. You know how to treat me.", "Skål! ...That's good.", "To us." }), 1);
			GiveDrink(P(), a, d);
		}
	}

	// ================================================================== NPC-initiated prompts
	void PromptAnswered(RE::Actor* a, const std::string& act, const std::string& ans)
	{
		if (!a) return;
		std::scoped_lock l(g_lock);
		Rel& r = GetRel(a);
		const double now = Now();
		const bool yes = ans == "a" || ans == "x";
		if (act == "reunion") BondReunion(a, r, ans, r.awayDays);
		r.lastInit = now;
		if (yes && act.starts_with("sit_")) FriendCare(a, r, "i_" + act, 1);
		if (act == "fr_npc_offer") FriendNpcOfferAnswer(a, r, ans);   // (1.1) {he} asked whether you want to be friends
		if (ans == "b" && act != "guilt_trip") r.lastDeclined = now;
		if (ans == "b") {   // (1.2.8) saying no to someone is not easy either
			static const std::unordered_map<std::string_view, float> no = { { "kiss", 2 }, { "hug", 2 }, { "hands", 2 }, { "embrace", 2 },
				{ "carry", 2 }, { "sex", 2 }, { "strip", 2 }, { "proposition", 3 }, { "date_invite", 3 }, { "admire_approach", 3 },
				{ "claim", 4 }, { "npc_propose", 5 }, { "confess", 5 }, { "fr_npc_offer", 2 }, { "fr_plus_ask", 2 } };
			if (auto s = no.find(act); s != no.end()) RejectStress(a, r, s->second, true);
		}
		if (ans == "a" && (act == "claim" || act == "npc_propose" || act == "confess")) StressFor(-8.0f, "saying yes to {n}", a);
		if (act == "confront") StressFor(4.0f, "{n} confronts you", a);   // (1.2.8) a jealous scene is never restful
		if (act == "love_say") {   // (1.1) "I just wanted to say: I love you" - one button
			if (ans != "t") {
				const float k = GetTraits(a).pers == kAloof ? 2.0f : 1.0f;   // from someone who rarely says it, it means twice as much
				Gain(r.aff, 1.0f * k); Gain(r.trust, 1.0f * k);
				if (r.stage >= kPartner) r.content = std::min(100.0f, r.content + 3.0f * k);
				Face(a, "love", 5);
			}
		}
		if (act == "guilt_trip") {   // (1.1) Guilt: "No, it's fine... I'm not important anyway."
			r.lastGuilt = now;
			if (ans == "a") {
				r.guiltWins = std::min(r.guiltWins + 1, 10);   // it worked - {he} will try it again
				if (r.stage >= kPartner) r.content = std::min(100.0f, r.content + 5.0f);
				Gain(r.aff, 2);
				Quote(a, Pick(std::vector<const char*>{ "…You mean that? Alright. Alright.", "Then show me sometimes. That's all I ask.", "…Thank you. I needed that." }), 1);
				Face(a, "smile", 4);
			} else if (ans == "b") {
				r.guiltWins = std::max(0, r.guiltWins - 1);
				Add(r.aff, -2); if (r.stage >= kPartner) r.content = std::max(0.0f, r.content - 3.0f);
				Quote(a, Pick(std::vector<const char*>{ "…See? That's exactly what I mean.", "Guilty? I'm only telling you how I feel." }), 2);
				Face(a, "sad", 4);
			}
			spdlog::info("guilt: {} -> {} (wins {})", Name(a), ans, r.guiltWins);
		}
		if (act == "cling_ask") {   // (1.1) Clingy: "do you still love me?"
			if (ans == "a") {
				Gain(r.trust, 2); Gain(r.aff, 1); if (r.stage >= kPartner) r.content = std::min(100.0f, r.content + 4.0f);
				Quote(a, Pick(std::vector<const char*>{ "…Good. I just needed to hear it.", "Say it again sometime? Not now. Later.", "I know, I know. I just like hearing it." }), r.friendMode ? 6 : 1);
				Face(a, "love", 4);
			} else {
				Add(r.aff, -2); if (r.stage >= kPartner) r.content = std::max(0.0f, r.content - 3.0f);
				Quote(a, Pick(std::vector<const char*>{ "Oh. …Alright.", "You didn't say it. …It's fine. It's fine." }), 2);
				Face(a, "sad", 4);
			}
		}
		if (act == "cling_nerve") {   // (1.1) every so often: "I'm not getting on your nerves, am I?"
			if (ans == "a") {
				Gain(r.trust, 3); if (r.stage >= kPartner) r.content = std::min(100.0f, r.content + 6.0f);
				Quote(a, "Really? …Thank you. I know I'm a lot sometimes.", r.friendMode ? 6 : 1);
				Face(a, "love", 5);
			} else {
				r.clingQuietUntil = now + 3.0;
				Add(r.aff, -1); if (r.stage >= kPartner) r.content = std::max(0.0f, r.content - 2.0f);
				Quote(a, "Oh… I'm sorry. I'll give you some space. I'll try, I promise.", 2);
				Face(a, "sad", 5);
			}
			spdlog::info("clingy: {} asked whether {} gets on your nerves -> {}", Name(a), IsFemale(a) ? "she" : "he", ans);
		}   // (1.1) {he} asked whether you want to be friends
		if (act == "fr_plus_ask") {   // (1.1) the best friend asked: yes means friends with benefits from now on, no changes nothing
			r.fLastAsk = now;
			if (ans == "a") { r.fwb = 1; r.lastIntimate = now; Quote(a, "Good. And tomorrow we're still exactly who we were.", 1); Toast(Fill("You and {n}: best friends - with benefits.", a), 6); }
			else { Quote(a, Pick(std::vector<const char*>{ "Of course. Forget I asked - nothing changes between us.", "Fair enough. Friends it is. Always." }), 6); Face(a, "smile", 4); }
			spdlog::info("friendship: {} asked for more between friends -> {}", Name(a), ans);
		}   // (1.1) a drink, a moment in the rain: friendship grows
		if ((act == "sleep_after" || act == "sleep_cuddle") && ans == "a") StressFor(-20.0f, "a night in {n}'s arms", a);
		if (act == "sit_comfort" && ans == "a") StressFor(-12.0f, "{n} holds you", a);
		if (act == "sit_drink" && ans == "a") {
			// she buys you one - and one for herself: you drink together
			auto d = TavernDrink();
			const RE::FormID did = d ? d->GetFormID() : 0;
			Toast(Fill(d ? Tf("{n} buys you {0}. You drink together.", { d->GetName() }) : std::string("{n} buys you a drink. You drink together."), a), 1);
			// you really drink it: into your hand and down - Stress and Fear lowers your stress as with any drink,
			// and Heartbound counts it through the same equip event as drinking from your inventory
			if (d) {
				P()->AddObjectToContainer(d, nullptr, 1, nullptr);
				RE::ActorEquipManager::GetSingleton()->EquipObject(P(), d);
			}
			GiveDrink(a, a, did);
			Quote(a, Pick(std::vector<const char*>{ "To good company!", "Skål!", "Here's to you. Drink up!" }), 1);
		}
		if (act.starts_with("sit_")) {
			if (ans == "b") { Add(r.aff, -2); Add(r.desire, -3); r.lastRejected = now; Quote(a, act == "sit_mara" ? "...I see. Forget I asked." : "Fine. Suit yourself.", 2); Face(a, "sad", 4); }
			else if (ans == "x") { Gain(r.aff, 1); }
			else { Gain(r.aff, 3); Gain(r.trust, 2); AddSpark(a, r, 1.5f); }
		} else if (act == "strip") {
			const auto t = GetTraits(a);
			if (ans == "a") { Gain(r.desire, 6); Gain(r.aff, 2); Face(a, "love", 6); }
			else {
				Add(r.aff, ans == "b" ? -3.0f : -1.0f); r.lastRejected = now; r.lastHurt = now; Add(r.desire, -6);
				const char* l = t.pers == kBold ? "Ha! Suit yourself. You know where to find me." :
					t.pers == kPlayful ? "Oh, come on! ...Fine. But you'll regret it." :
					t.pers == kInfatuated ? "I... I thought you'd want me. Is something wrong with me?" : "...Right. I'll get dressed.";
				Quote(a, l, 2);
				Face(a, t.pers == kBold || t.pers == kPlayful ? "happy" : "sad", 5);
			}
		} else if (act == "bed_join") {
			// (1.4) Nexus: "Not tonight" when {he} wants to join you in bed is no rejection - no points lost, no sulking
			if (ans == "b") { Quote(a, Pick(std::vector<const char*>{ "Alright. Sleep well.", "Another night, then.", "Mm. Rest, then." }), 0); Face(a, "smile", 3); }
		} else if (act == "kiss" || act == "hug" || act == "hands" || act == "embrace" || act == "carry" || act == "sex" || act == "reunion") {
			if (ans == "b") {
				const float hurt = act == "sex" ? 3.0f : 2.0f;
				Add(r.aff, -hurt); Add(r.desire, -4); r.lastHurt = now; r.lastRejected = now;
				Quote(a, act == "sex" ? "Oh… never mind. Another time." : "…I see.", 2);
				Face(a, "sad", 4);
			}
		} else if (act == "confront") {
			if (ans == "a") {
				const int c = Chance(a, "apologize");
				if (Rand01() * 100 < static_cast<float>(std::max(c, 15))) { Add(r.jeal, -35); r.confrontPending = false; Quote(a, Pick(Txt::apologyOk), 1); Face(a, "sad", 3); }
				else { Add(r.trust, -5); Quote(a, Pick(Txt::apologyBad), 2); Face(a, "angry", 4); }
			} else if (ans == "x") {
				r.confrontPending = false;
				const int c = Chance(a, "poly_talk");
				if (c > 0 && Rand01() * 100 < static_cast<float>(c)) { r.polyOverride = 1; Add(r.jeal, -45); Quote(a, "…If you don't love me any less. Then I'll try.", 1); }
				else { Add(r.jeal, 10); Add(r.aff, -6); Quote(a, "Both of us? You can't be serious.", 3); Face(a, "angry", 5); }
			} else {
				Add(r.jeal, 12); Add(r.aff, -10); Add(r.trust, -10);
				Face(a, "angry", 6);
				if (Cfg("breakups") && r.stage >= kPartner && (r.jeal >= 85 || r.aff < 30)) {
					r.stage = kFriend; r.desire = std::min(r.desire, 10.0f);
					Quote(a, "Then we are finished.", 3);
					Toast(Fill("{n} has broken up with you.", a), 2);
					UpdateStage(a, r, false);
				} else {
					Quote(a, "So that's how you talk to me.", 3);
				}
				r.confrontPending = false;
			}
		} else if (act == "admire_approach") {
			r.admirerDone = true;
			if (ans == "a") { Gain(r.aff, 10); Gain(r.desire, 14); Quote(a, "I knew you were the one I've been looking for.", 1); Face(a, "blush", 6); }
			else if (ans == "x") { Gain(r.aff, 7); Quote(a, "Then… we'll just talk. For now.", 0); Face(a, "smile", 4); }
			else { Add(r.desire, -10); r.lastRejected = now; Quote(a, "Oh. Sorry to bother you.", 2); Face(a, "sad", 4); }
		} else if (act == "proposition" || act == "date_invite") {
			if (ans == "a") { Gain(r.desire, 6); ArrangeMeeting(a, act == "proposition" && r.stage < kPartner); }
			else if (ans == "x") { Quote(a, "Pity. Maybe another time.", 0); }
			else { Add(r.aff, -4); Add(r.desire, -8); r.lastRejected = now; r.blockedUntil = now + 3.0; Quote(a, "…Forget I asked.", 2); Face(a, "sad", 4); }
		} else if (act == "claim") {   // (1.1) Commanding: "You're mine now" - she makes it official
			r.lastClaim = now;
			if (ans == "a") {
				r.stage = kPartner; r.affair = false; Gain(r.aff, 8); Gain(r.trust, 10); Gain(r.desire, 6); SendEvent("HB_Milestone", "partner", 0.0f, a);
				Quote(a, Pick(std::vector<const char*>{ "Good. Then that's settled.", "I knew you'd say yes. I always know.", "Then you're mine. Don't forget it." }), 1);
				Toast(Fill("♥ {n} is now your partner.", a), 4);
				Face(a, "love", 6);
			} else if (ans == "x") {
				Quote(a, "Think fast, then. I won't wait forever.", 0);
			} else {
				Add(r.aff, -6); Add(r.desire, -8); r.lastRejected = now;
				Quote(a, "Hm. Your loss. I don't ask twice.", 2);
				Face(a, "angry", 4);
			}
		} else if (act == "npc_propose") {   // (1.1) Commanding: she asks for your hand
			r.lastClaim = now; r.lastPropose = now;
			if (ans == "a") {
				r.stage = kEngaged; Gain(r.aff, 10); Gain(r.trust, 10); SendEvent("HB_Milestone", "engaged", 0.0f, a);
				Quote(a, Pick(std::vector<const char*>{ "Then it's decided. Find us a priest - or I will.", "Good. I'd have asked again anyway." }), 1);
				Toast(Fill("♥ You are now engaged to {n}.", a), 4);
				Face(a, "love", 8);
			} else if (ans == "x") {
				Quote(a, "Not yet? Fine. But I'm not letting you go.", 0);
			} else {
				Add(r.aff, -8); Add(r.trust, -5); r.lastRejected = now;
				Quote(a, "...I see. Then we stay as we are.", 2);
				Face(a, "sad", 5);
			}
		} else if (act == "confess") {
			r.confessed = true;
			r.secret = false;
			r.lastConfess = now;
			if (ans == "a") {
				r.stage = kPartner; r.heartbroken = false; Gain(r.aff, 10); Gain(r.trust, 10); Gain(r.desire, 10); SendEvent("HB_Milestone", "reconciled", 0.0f, a);
				Quote(a, "You... really? I've waited so long to hear that.", 1);
				Toast(Fill("♥ {n} is now your partner.", a), 4);
				Face(a, "love", 8);
			} else if (ans == "x") {
				r.confessed = false; r.secret = true; r.blockedUntil = now + 3.0;
				Add(r.aff, -2);
				Quote(a, "I understand. I... I'll wait. Just don't make me wait forever.", 2);
				Face(a, "sad", 5);
			} else {
				r.rejections++;
				Add(r.aff, -18); Add(r.trust, -10);
				r.stage = kFriend;
				Heartbreak(a, r, false);
			}
		} else if (act == "worry") {
			r.lastWorry = now;
			if (ans == "a") { Gain(r.aff, 3); Gain(r.trust, 4); StressFor(-8.0f, "{n} looked after you", a); }
			else if (ans == "b") { Add(r.aff, -2); Quote(a, "Fine. Next time I'll just watch you die, then.", 2); }
		} else if (act == "neglect" && GetTraits(a).pers == kDomineering) {   // (1.1) she doesn't plead - she demands
			r.neglected = false;
			if (ans == "a") { Gain(r.aff, 2); Gain(r.trust, 2); Quote(a, "Good. Remember that next time.", 1); }
			else if (ans == "x") { Add(r.aff, -7); Add(r.trust, -5); Quote(a, "More important than me? Nothing is more important than me.", 2); Face(a, "angry", 5); }
			else {
				Add(r.aff, -12); Add(r.trust, -10); Face(a, "angry", 6);
				if (Cfg("breakups") && r.aff < 45) {
					r.stage = kFriend; r.desire = std::min(r.desire, 10.0f);
					Quote(a, "No one speaks to me like that. We're done - and you'll regret it.", 3);
					Toast(Fill("{n} has broken up with you.", a), 2);
				} else {
					Quote(a, "Watch your tongue. I won't warn you again.", 3);
				}
			}
		} else if (act == "summon") {   // (1.1) Domineering: "You. Here. Now."
			r.lastClaim = now;
			if (ans == "a") { Gain(r.aff, 3); Gain(r.desire, 4); BondCare(a, r, 5.0f); Quote(a, Pick(std::vector<const char*>{ "Good. That's how it should be.", "See? Was that so hard?" }), 1); Face(a, "smile", 4); }
			else if (ans == "x") { Add(r.aff, -3); Quote(a, "Don't keep me waiting long.", 2); Face(a, "annoyed", 4); }
			else { Add(r.aff, -7); Add(r.trust, -4); r.lastRejected = now; Quote(a, "You'll regret ignoring me.", 3); Face(a, "angry", 5); }
		} else if (act == "neglect") {
			r.neglected = false;
			if (ans == "a") {
				if (Rand01() < 0.75f) { Gain(r.trust, 4); Gain(r.aff, 3); Quote(a, "...Then show me. Stay a while.", 1); }
				else { Add(r.trust, -2); Quote(a, "Words. Always just words.", 2); }
			} else if (ans == "x") { Add(r.aff, -4); Add(r.trust, -3); Quote(a, "Things to do. There always are.", 2); Face(a, "sad", 5); }
			else {
				Add(r.aff, -9); Add(r.trust, -8); Face(a, "angry", 6);
				if (Cfg("breakups") && r.aff < 35) {
					r.stage = kFriend; r.desire = std::min(r.desire, 10.0f);
					Quote(a, "A scene? Then let me end it. We're done.", 3);
					Toast(Fill("{n} has broken up with you.", a), 2);
				} else {
					Quote(a, "Don't you dare talk to me like that.", 3);
				}
			}
		} else if (act == "gift") {
			// the NPC gives something - Papyrus hands the item over
		}
		UpdateStage(a, r);
		(void)yes;
	}

	// ================================================================== meetings
	void ArrangeMeeting(RE::Actor* a, bool affair, int forceType)
	{
		std::scoped_lock l(g_lock);
		if (g_rdv.active) return;
		g_rdv = {};
		g_rdv.actor = a->GetFormID();
		g_rdv.affair = affair;
		// the NPC decides: at home in bed (if not travelling with the player) or outside at a wall
		const bool follower = a->IsPlayerTeammate();
		g_rdv.type = forceType >= 0 ? forceType : ((!follower && Rand01() < 0.5f) ? kRdvHome : kRdvOutside);
		if (auto sp = Spouse(a); sp && g_rdv.type == kRdvHome) {
			// married: never at home - somewhere quiet, where nobody knows them
			g_rdv.type = kRdvOutside;
			const std::string spn = sp->GetName() ? sp->GetName() : "";
			if (const auto* spf = FindSpecial(a); !(spf && spf->invite))
				Quote(a, !spn.empty() ? Tf("Not at my house - {0} sleeps there. I'll find us a quiet place. Watch for my sign.", { spn }) :
					std::string(sp->IsFemale() ? "Not at my house - my wife sleeps there. I'll find us a quiet place. Watch for my sign." :
					                             "Not at my house - my husband sleeps there. I'll find us a quiet place. Watch for my sign."), 1);
		}
		const double day = std::floor(Now());
		const float startHour = 21.0f + std::floor(Rand01() * 3.0f);   // 21, 22 or 23 o'clock
		double start = day + startHour / 24.0;
		if (Now() > start - 1.0 / 24.0) start += 1.0;   // too late for tonight: tomorrow
		g_rdv.start = start;
		g_rdv.end = start + 3.0 / 24.0;
		g_rdv.active = false;   // becomes active when Papyrus reports the spot
		SendEvent("HB_Initiative", g_rdv.type == kRdvHome ? "meet_home" : "meet_spot", static_cast<float>(g_rdv.type), a);
	}

	void SetMeetingSpot(RE::Actor* a, RE::TESObjectREFR* spot, const std::string& place, int type)
	{
		std::scoped_lock l(g_lock);
		if (!a || g_rdv.actor != a->GetFormID()) return;
		g_rdv.type = type;
		g_rdv.spot = spot ? spot->GetFormID() : 0;
		if (spot) {
			const auto p = spot->GetPosition();
			g_rdv.x = p.x; g_rdv.y = p.y; g_rdv.z = p.z;
			auto ws = spot->GetWorldspace();
			g_rdv.worldOrCell = ws ? ws->GetFormID() : (spot->GetParentCell() ? spot->GetParentCell()->GetFormID() : 0);
		}
		strncpy_s(g_rdv.place, GameStr(place.c_str()).c_str(), _TRUNCATE);
		g_rdv.active = true;
		Rel& r = GetRel(a);
		r.dates++;
		const int h = static_cast<int>(std::lround((g_rdv.start - std::floor(g_rdv.start)) * 24.0)) % 24;
		const bool tonight = std::floor(g_rdv.start) <= std::floor(Now());
		const std::string when = Tf(tonight ? "tonight at {0}:00" : "tomorrow at {0}:00", { std::to_string(h) });
		const std::string placeU = GameStr(place.c_str());
		if (type == kRdvHome)
			Toast(Fill(placeU.empty() ? Tf("♥ Date: {n} expects you {0} at {his} home.", { when }) : Tf("♥ Date: {n} expects you {0} at {his} home ({1}).", { when, placeU }), a), 1);
		else
			Toast(Fill(Tf("♥ Date: {0} – {1}. {n} will be waiting for you there.", { when, placeU.empty() ? Tr("behind the houses") : placeU }), a), 1);
		std::string dest = "-";
		if (spot) {
			if (auto tp = spot->extraList.GetByType<RE::ExtraTeleport>(); tp && tp->teleportData) {
				auto other = tp->teleportData->linkedDoor.get();
				auto oc = other ? other->GetParentCell() : nullptr;
				if (oc && type == kRdvHome) g_rdv.homeCell = oc->GetFormID();
				dest = oc ? std::string(oc->GetFullName()) + fmt::format(" ({:08X})", oc->GetFormID()) : "?";
			}
		}
		spdlog::info("meeting {} type {} at {:.3f} ({}) spot {:08X} leads to {}", Name(a), type, g_rdv.start, place, g_rdv.spot, dest);
	}

	void MeetingDone(RE::Actor* a, int result)
	{
		std::scoped_lock l(g_lock);
		if (!a || g_rdv.actor != a->GetFormID()) return;
		Rel& r = GetRel(a);
		if (result == 1) SceneEnded(a, "meeting");
		else if (result == 0) { Add(r.aff, -3); Add(r.desire, -6); r.lastRejected = Now(); }
		g_rdv = {};
	}

	void MeetingTick()
	{
		std::scoped_lock l(g_lock);
		if (!g_rdv.active) return;
		auto a = RE::TESForm::LookupByID<RE::Actor>(g_rdv.actor);
		const double now = Now();
		if (!a || a->IsDead()) { g_rdv = {}; return; }
		if (now > g_rdv.end && !g_rdv.met && g_rdv.playerCame) {
			// (1.4, Nexus) you were there and waited - she did not make it. That is not you standing {him} up.
			spdlog::info("meeting: {} did not make it, you were there (came at {:.4f}, fetched {}) - no blame", Name(a), g_rdv.cameAt, g_rdv.fetched);
			Toast(Fill("{n} could not make it to your date. {He} is sorry - it was not your fault.", a), 2);
			SendEvent("HB_Initiative", "meet_release", 0, a);
			g_rdv = {};
			return;
		}
		if (now > g_rdv.end && !g_rdv.met) {
			Rel& r = GetRel(a);
			Add(r.aff, -12); Add(r.trust, -15); Add(r.desire, -15);
			OslNudge(a, -15.0f, "Heartbound: stood up");
			StressFor(5.0f, "you stood {n} up", a);   // (1.2.8)
			if (r.aff >= 72.0f) LegendeAct("heart_broken", 0.5f, a);   // (1.1) checked before the -12 above: {he} cared a lot
			r.stoodUp++; r.lastHurt = now; r.blockedUntil = now + 7.0;
			Toast(Fill("{n} waited for you in vain. {He} is hurt.", a), 2);
			SendEvent("HB_Initiative", "meet_release", 0, a);
			UpdateStage(a, r);
			g_rdv = {};
			return;
		}
		auto player = P();
		if (!g_rdv.prepared && now >= g_rdv.start - 0.5 / 24.0) {
			g_rdv.prepared = true;
			SendEvent("HB_Initiative", "meet_prepare", static_cast<float>(g_rdv.type), a);
			return;
		}
		if (g_rdv.prepared && !g_rdv.met) {
			static auto lastDiag = std::chrono::steady_clock::time_point{};
			if (std::chrono::steady_clock::now() - lastDiag > std::chrono::seconds(6)) {
				lastDiag = std::chrono::steady_clock::now();
				spdlog::info("meeting check: now {:.4f} start {:.4f} busy {} same cell {} loaded {} dist {:.0f}", now, g_rdv.start, AI::busy.load(),
					a->GetParentCell() == player->GetParentCell(), a->Is3DLoaded(), a->GetPosition().GetDistance(player->GetPosition()));
			}
		}
		if (g_rdv.prepared && !g_rdv.met && now >= g_rdv.start - 0.25 / 24.0) {
			// (1.4, Nexus) are you at the meeting place? Then a no-show is hers - and if she is stuck somewhere, she is brought over once, unseen
			bool here = false;
			if (g_rdv.type == kRdvHome) {
				auto pc = player->GetParentCell();
				here = g_rdv.homeCell ? (pc && pc->GetFormID() == g_rdv.homeCell) :
				                        (player->GetWorldspace() && player->GetWorldspace()->GetFormID() == g_rdv.worldOrCell && player->GetPosition().GetDistance({ g_rdv.x, g_rdv.y, g_rdv.z }) < 700.0f);
			} else {
				auto ws = player->GetWorldspace();
				const RE::FormID where = ws ? ws->GetFormID() : (player->GetParentCell() ? player->GetParentCell()->GetFormID() : 0);
				here = where == g_rdv.worldOrCell && player->GetPosition().GetDistance({ g_rdv.x, g_rdv.y, g_rdv.z }) < 700.0f;
			}
			if (here && now >= g_rdv.start) {
				if (!g_rdv.playerCame) { g_rdv.playerCame = true; g_rdv.cameAt = now; spdlog::info("meeting: you are at the meeting place ({:.4f})", now); }
				const bool closeBy = a->Is3DLoaded() && a->GetParentCell() == player->GetParentCell() && a->GetPosition().GetDistance(player->GetPosition()) < 1500.0f;
				if (!g_rdv.fetched && !closeBy && now - g_rdv.cameAt > 0.25 / 24.0 && !AI::busy) {
					g_rdv.fetched = true;
					spdlog::info("meeting: {} is not coming (loaded {} same cell {}) - brought over", Name(a), a->Is3DLoaded(), a->GetParentCell() == player->GetParentCell());
					SendEvent("HB_Initiative", "meet_fetch", static_cast<float>(g_rdv.type), a);
					return;
				}
			}
		}
		if (g_rdv.prepared && !g_rdv.met && now >= g_rdv.start - 0.25 / 24.0 && !AI::busy) {
			bool arrived = false;
			if (g_rdv.type == kRdvHome) {
				arrived = a->Is3DLoaded() && a->GetParentCell() == player->GetParentCell() && a->GetPosition().GetDistance(player->GetPosition()) < (g_rdv.fetched ? 1600.0f : 900.0f);
			} else {
				const RE::NiPoint3 spot{ g_rdv.x, g_rdv.y, g_rdv.z };
				// (1.4) brought over (she was stuck): the spot may be a little off where she can stand - she walks up to you anyway (meet_arrived)
				arrived = player->GetPosition().GetDistance(spot) < (g_rdv.fetched ? 700.0f : 500.0f) && a->Is3DLoaded() &&
				          a->GetPosition().GetDistance(player->GetPosition()) < (g_rdv.fetched ? 1600.0f : 900.0f);
			}
			if (arrived) {
				g_rdv.met = true;
				AI::SetBusy(true);
				SendEvent("HB_Initiative", "meet_arrived", static_cast<float>(g_rdv.type), a);
			}
		}
	}

	std::string MeetingGuide()
	{
		std::scoped_lock l(g_lock);
		if (!g_rdv.active || g_rdv.met || !Cfg("guide")) return {};
		const double now = Now();
		if (now < g_rdv.start - 2.0 / 24.0) return {};
		auto a = RE::TESForm::LookupByID<RE::Actor>(g_rdv.actor);
		if (!a) return {};
		auto player = P();
		std::string head = "♥ " + Name(a) + " · ";
		const int h = static_cast<int>(std::lround((g_rdv.start - std::floor(g_rdv.start)) * 24.0)) % 24;
		const std::string when = now < g_rdv.start ? Tf("from {0}:00", { std::to_string(h) }) : Tr("waiting now");
		RE::NiPoint3 target;
		bool known = false;
		auto ws = player->GetWorldspace();
		if (g_rdv.spot && ws && ws->GetFormID() == g_rdv.worldOrCell) {
			target = { g_rdv.x, g_rdv.y, g_rdv.z };
			known = true;
		} else if (g_rdv.type == kRdvHome && a->Is3DLoaded() && a->GetParentCell() == player->GetParentCell()) {
			target = a->GetPosition();
			known = true;
		}
		std::string place = g_rdv.place[0] ? g_rdv.place : (g_rdv.type == kRdvHome ? Tf("at {0}'s home", { Name(a) }) : Tr("Meeting place"));
		if (!known) return head + place + " · " + when;
		const auto pp = player->GetPosition();
		const float dx = target.x - pp.x, dy = target.y - pp.y;
		const float dist = std::sqrt(dx * dx + dy * dy) / 70.0f;   // ~meters
		float ang = std::atan2(dx, dy) - player->GetAngleZ();
		while (ang > 3.14159f) ang -= 6.28318f;
		while (ang < -3.14159f) ang += 6.28318f;
		const char* arrows[] = { "↑", "↗", "→", "↘", "↓", "↙", "←", "↖" };
		int idx = static_cast<int>(std::lround(ang / (3.14159f / 4.0f)));
		idx = ((idx % 8) + 8) % 8;
		return head + place + " · " + arrows[idx] + " " + std::to_string(static_cast<int>(dist)) + " m · " + when;
	}

	// ================================================================== upkeep
	// ---- violence: you hit someone Heartbound knows (not a follower - in a fight anyone can catch a stray blow)
	namespace
	{
		struct HitSink : RE::BSTEventSink<RE::TESHitEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* e, RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				if (!e || !e->cause || !e->target || !e->cause->IsPlayerRef()) return RE::BSEventNotifyControl::kContinue;
				auto a = e->target->As<RE::Actor>();
				if (!a || a->IsDead() || !IsRomanceable(a) || a->IsPlayerTeammate()) return RE::BSEventNotifyControl::kContinue;
				// self-defence: she was attacking you - that is a fight, not abuse
				if (a->IsInCombat()) {
					if (auto ct = a->GetActorRuntimeData().currentCombatTarget.get(); ct && ct.get() == P()) return RE::BSEventNotifyControl::kContinue;
				}
				// only a real blow counts: a weapon or fist, or a hostile spell - not a drink, a buff or one of our own effects
				auto src = e->source ? RE::TESForm::LookupByID(e->source) : nullptr;
				bool blow = src && src->Is(RE::FormType::Weapon);   // fists are the Unarmed weapon too
				if (auto mi = src ? src->As<RE::MagicItem>() : nullptr) blow = mi->IsHostile();
				if (!blow) { spdlog::info("hit ignored: {} touched by {:08X} (not a blow)", Name(a), e->source); return RE::BSEventNotifyControl::kContinue; }
				const RE::FormID id = a->GetFormID();
				SKSE::GetTaskInterface()->AddTask([id] { OnPlayerHit(id); });
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	void OnPlayerHit(RE::FormID id)
	{
		if (g_off) return;
		auto a = RE::TESForm::LookupByID<RE::Actor>(id);
		if (!a) return;
		std::scoped_lock l(g_lock);
		Rel* rp = FindRel(id);
		if (!rp) return;   // a stranger: that is a matter for the guards and your reputation, not for your heart
		Rel& r = *rp;
		if (r.lifeState == 1 || r.lifeState == 2) return;   // she follows you: in a fight a stray blow happens
		const double now = Now();
		if (now - r.lastHit < 0.0007) return;   // one blow, not every frame of a power attack (~1 minute game time)
		const bool sameDay = now - r.lastHit < 1.0;
		r.lastHit = now;
		r.hits++;
		const bool close = r.stage >= kSmitten || r.affair;
		// (1.1) people talk: Legende turns it into a rumour (and Heartbound hears it back from everyone who heard it)
		if (r.friendMode) LegendeAct("friend_betrayed", 0.0f, a);
		else if (close) LegendeAct("partner_mistreated", sameDay && r.hits > 1 ? 2.0f : 1.0f, a);
		Add(r.fear, close ? 30.0f : 22.0f);
		Add(r.aff, close ? -14.0f : -8.0f);
		Add(r.trust, close ? -22.0f : -12.0f);
		r.desire = std::max(0.0f, r.desire - 15.0f);
		r.lastHurt = now;
		const auto t = GetTraits(a);
		UI::EmoteSym(a, "disgust");
		SKSE::GetTaskInterface()->AddTask([id] {
			std::thread([id] {
				std::this_thread::sleep_for(std::chrono::milliseconds(900));
				SKSE::GetTaskInterface()->AddTask([id] { if (auto x = RE::TESForm::LookupByID<RE::Actor>(id)) UI::EmoteSym(x, "fear"); });
			}).detach();
		});
		const char* line = t.pers == kBold || t.pers == kProud || t.pers == kCommanding || t.pers == kDomineering ? (close ? "You... you hit me. After everything. Don't you ever touch me again." : "Try that again and you'll lose the hand.")
		                 : close ? (r.hits > 1 ? "Please... please stop. I'll do anything, just stop." : "Why...? Why would you do that to me?")
		                         : "Gods! Stay away from me!";
		Quote(a, line, 2);
		Face(a, "hurt", 8);
		StressAdd(4.0f, "what you just did");
		spdlog::info("hit: {} fear {:.0f} aff {:.0f} trust {:.0f} (hit #{})", Name(a), r.fear, r.aff, r.trust, r.hits);
		if (close && r.hits >= 3 && !r.heartbroken) Heartbreak(a, r, false);   // three times is the end
		UpdateStage(a, r);
	}

	// (1.2.8) someone you love dies: grief (Stress and Fear)
	void OnLovedOneDied(RE::FormID id)
	{
		if (g_off) return;
		auto a = RE::TESForm::LookupByID<RE::Actor>(id);
		if (!a) return;
		std::scoped_lock l(g_lock);
		Rel* r = FindRel(id);
		if (!r) return;
		float d = r->stage >= kMarried ? 30.0f : r->stage >= kPartner ? 25.0f : r->stage >= kSmitten ? 10.0f : r->aff >= 70.0f ? 6.0f : 0.0f;
		if (r->heartbroken || r->movedOn) d *= 0.5f;
		spdlog::info("died: {} (stage {}, aff {:.0f}) - grief {:.0f}", Name(a), r->stage, r->aff, d);
		if (d > 0.0f) StressFor(d, "losing {n}", a);
	}

	namespace
	{
		struct DeathSink : RE::BSTEventSink<RE::TESDeathEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* e, RE::BSTEventSource<RE::TESDeathEvent>*) override
			{
				if (!e || !e->dead || !e->actorDying) return RE::BSEventNotifyControl::kContinue;
				const RE::FormID id = e->actorDying->GetFormID();
				SKSE::GetTaskInterface()->AddTask([id] { OnLovedOneDied(id); });
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	void RegisterHitSink()
	{
		static HitSink sink;
		static DeathSink death;   // (1.2.8)
		if (auto src = RE::ScriptEventSourceHolder::GetSingleton()) { src->AddEventSink<RE::TESHitEvent>(&sink); src->AddEventSink<RE::TESDeathEvent>(&death); }
	}

	void DailyUpkeep()
	{
		std::scoped_lock l(g_lock);
		const int day = Today();
		for (auto& [id, r] : g_rels) {
			if (r.lastDecay < 0) { r.lastDecay = day; continue; }
			int steps = std::min(30, day - static_cast<int>(r.lastDecay));
			if (steps <= 0) continue;
			auto a = RE::TESForm::LookupByID<RE::Actor>(id);
			for (int i = 0; i < steps; ++i) {
				Add(r.jeal, -6);
				if (r.fear > 0) r.fear = std::max(0.0f, r.fear - (r.fear > 50 ? 0.5f : 1.0f));   // fear fades very slowly
				const float floor = r.stage >= kPartner ? 20.0f : 0.0f;
				if (!r.friendMode) r.desire = std::max(floor, r.desire - 4.0f);   // a friend's desire is frozen, not lost
				const double absent = (r.lastDecay + i + 1) - r.lastSeen;
				if (r.stage >= kPartner && absent > 3.0) {
					r.aff = std::max(40.0f, r.aff - 0.5f);
					Add(r.desire, 7);   // longing
				}
				if (r.stage >= kPartner && absent >= 2.0) { r.reunionPending = true; r.awayDays = static_cast<float>(absent); }
				if (r.stage >= kPartner && !r.neglected && absent >= ((GetTraits(a).pers == kDomineering || GetTraits(a).pers == kClingy) ? 3.0 : GetTraits(a).pers == kGuilt ? 4.0 : GetTraits(a).pers == kAloof ? 10.0 : 6.0) && GetTraits(a).pers != kProud) {
					r.neglected = true;
					LegendeAct("partner_neglected", 0.5f, a);   // (1.1) left alone for days - the neighbours notice
				}   // (1.1) Domineering: she expects you back soon
				if (r.heartbroken && a && r.lastDecay + i + 1 >= r.healDay) HealHeart(a, r);
				if (r.stage < kPartner && absent > 10.0) r.aff = std::max(0.0f, r.aff - 0.3f);
				BondDaily(a, r, absent, r.lastDecay + i + 1);
				FriendDaily(a, r, absent);
				if (a && GetTraits(a).pers == kFickle && r.stage >= kSmitten && !r.friendMode && !r.heartbroken) {   // (1.1) Fickle: dull days cost
					if (r.lastNovel < 0) r.lastNovel = r.lastDecay + i;
					if ((r.lastDecay + i + 1) - r.lastNovel > 3.0) {
						r.aff = std::max(0.0f, r.aff - 1.5f); r.desire = std::max(0.0f, r.desire - 3.0f);
						if (r.stage >= kPartner) r.content = std::max(0.0f, r.content - 4.0f);
						if (!r.fickleBored) { r.fickleBored = true; Toast(Fill("{n} seems a little bored with you lately.", a), 3); spdlog::info("fickle: {} is bored", Name(a)); }
					}
				}
			}
			r.lastDecay = day;
			if (a) UpdateStage(a, r, false);
		}
	}

	void ImportORomance(RE::Actor* a, float love, int partner, float like, float hate)
	{
		if (!a || !IsRomanceable(a)) return;
		std::scoped_lock l(g_lock);
		Rel& r = GetRel(a);
		const float aff = Clamp(std::max(0.0f, like) * 0.5f + std::max(0.0f, love) * 2.0f - std::max(0.0f, hate) * 1.5f, 0, 92);
		r.aff = std::max(r.aff, aff);
		r.desire = std::max(r.desire, Clamp(love * 1.5f, 0, 60));
		if (partner == 1 && r.stage < kPartner) { r.stage = kPartner; r.aff = std::max(r.aff, 60.0f); r.trust = std::max(r.trust, 50.0f); }
		UpdateStage(a, r, false);
		spdlog::info("imported ORomance {} love {} like {} hate {} partner {} -> aff {:.0f} stage {}", Name(a), love, like, hate, partner, r.aff, r.stage);
	}

	// ================================================================== gestures (Fable-style: everyone watching reacts)
	int Gesture(const std::string& kind)
	{
		std::scoped_lock l(g_lock);
		auto player = P();
		std::vector<std::string> liked, likedFriendly, disliked;
		for (auto a : AI::NearbyActors(1300.0f)) {
			bool los = false;
			if (a->GetPosition().GetDistance(player->GetPosition()) > 500.0f && !a->HasLineOfSight(player, los)) continue;
			if (a->IsInCombat() || a->IsHostileToActor(player)) continue;
			const auto t = GetTraits(a);
			const float attr = Attraction(a);
			const bool romantic = kind == "wink" || kind == "kisshand";
			float bonus = 0;
			if (kind == "dance") bonus = t.pers == kPlayful ? 18 : t.pers == kProud ? -10 : 4;
			else if (kind == "kisshand") bonus = t.pers == kRomantic ? 18 : t.pers == kShy ? 6 : 0;
			else if (kind == "wink") bonus = t.pers == kPlayful || t.pers == kPassionate ? 14 : t.pers == kShy ? 8 : 0;
			else if (kind == "bow") bonus = t.pers == kProud || t.pers == kCommanding || t.pers == kDomineering ? 20 : t.pers == kRomantic ? 8 : 2;
			else if (kind == "laugh") bonus = t.pers == kPlayful ? 14 : 4;
			else if (kind == "salute") bonus = t.pers == kProud || t.pers == kDevoted ? 12 : 0;
			// (1.1) someone who isn't drawn to you that way can still like you as a person - Fable's blue heart
			const bool friendly = FriendlyOnly(a);
			const float base = romantic ? attr : (std::max(attr, friendly ? Likeability(a) : 0.0f) * 0.5f + 20.0f);
			const float score = base * 0.55f + bonus + Rand01() * 30.0f - 28.0f;
			Rel* r = FindRel(a->GetFormID());
			if (!r && score < 0) { disliked.push_back(Name(a)); continue; }
			Rel& rr = r ? *r : GetRel(a);
			if (rr.giftDay != Today()) { rr.giftDay = Today(); rr.giftsToday = 0; }
			if (score >= 0) {
				const float tired = rr.giftsToday >= 4 ? 0.3f : 1.0f;   // the same audience gets bored
				Gain(rr.aff, (1.0f + score / 25.0f) * tired);
				if (romantic && InterestAllowed(a)) Gain(rr.desire, (2.0f + score / 15.0f) * tired);
				rr.giftsToday++;
				if (romantic) AddSpark(a, rr, 0.4f * tired);
				(friendly ? likedFriendly : liked).push_back(Name(a));
				if (friendly) FriendCare(a, rr, "gesture", 1);
				Face(a, romantic && InterestAllowed(a) ? "blush" : "smile", 4);
			} else {
				Add(rr.aff, -0.5f);
				disliked.push_back(Name(a));
				Face(a, "puzzled", 3);
			}
			UpdateStage(a, rr, true);
		}
		auto join = [](const std::vector<std::string>& v) {
			std::string s;
			for (size_t i = 0; i < v.size() && i < 3; ++i) s += (i ? (i + 1 == std::min<size_t>(v.size(), 3) ? Tr(" and ") : std::string(", ")) : std::string()) + v[i];
			if (v.size() > 3) s += Tr(" and others");
			return s;
		};
		if (!liked.empty()) Toast(Tf(liked.size() == 1 ? "♥ {0} likes that." : "♥ {0} like that.", { join(liked) }), 1);
		if (!likedFriendly.empty()) Toast(Tf(likedFriendly.size() == 1 ? "♥ {0} likes you for it." : "♥ {0} like you for it.", { join(likedFriendly) }), 6);
		if (!disliked.empty()) Toast(Tf(disliked.size() == 1 ? "{0} rolls their eyes." : "{0} roll their eyes.", { join(disliked) }), 0);
		if (liked.empty() && likedFriendly.empty() && disliked.empty()) Toast("No one saw it.", 0);
		return static_cast<int>(liked.size() + likedFriendly.size());
	}

	// ================================================================== serialization helpers (Main.cpp)
	void SerializeAll(SKSE::SerializationInterface* s)
	{
		std::scoped_lock l(g_lock);
		if (s->OpenRecord('RELS', 1)) {
			const std::uint32_t n = static_cast<std::uint32_t>(g_rels.size());
			const std::uint32_t sz = sizeof(Rel);
			s->WriteRecordData(n);
			s->WriteRecordData(sz);
			for (auto& [id, r] : g_rels) {
				s->WriteRecordData(id);
				s->WriteRecordData(&r, sz);
			}
		}
		if (s->OpenRecord('RDVZ', 1)) {
			const std::uint32_t sz = sizeof(Rendezvous);
			s->WriteRecordData(sz);
			s->WriteRecordData(&g_rdv, sz);
			s->WriteRecordData(g_imported);
		}
		LegendeSaveStories(s);   // (1.1) the rumours each person has already taken to heart
		if (s->OpenRecord('HBOF', 1)) { const std::uint8_t off = g_off ? 1 : 0; s->WriteRecordData(off); }   // (1.1) prepared for removal
	}

	// (1.2.2) "About us..." in Skyrim's dialogue: HB_AboutUsMode follows the setting, HB_StageFaction's rank follows each
	// person's stage (the topic's conditions read both). Called from the per-second pass; only changed people are touched.
	namespace { std::unordered_map<RE::FormID, int> g_stageRank; }
	void SyncDialogueConditions()
	{
		static RE::TESGlobal* g = nullptr;
		static RE::TESFaction* f = nullptr;
		static bool looked = false;
		if (!looked) {
			looked = true;
			if (auto dh = RE::TESDataHandler::GetSingleton()) {
				g = dh->LookupForm<RE::TESGlobal>(0x970, "Herzensband.esp");
				f = dh->LookupForm<RE::TESFaction>(0x971, "Herzensband.esp");
			}
			if (!g || !f) spdlog::warn("about us: HB_AboutUsMode / HB_StageFaction not found (old Herzensband.esp?)");
		}
		AwwwSync();   // (1.2.4)
		if (g) g->value = static_cast<float>(Cfg("aboutUs"));
		if (!f) return;
		for (auto& [id, r] : AllRels()) {
			const int st = r->stage;
			if (auto it = g_stageRank.find(id); it != g_stageRank.end() && it->second == st) continue;
			if (auto a = RE::TESForm::LookupByID<RE::Actor>(id)) a->AddToFaction(f, static_cast<std::int8_t>(st));
			g_stageRank[id] = st;
		}
	}

	void DeserializeAll(SKSE::SerializationInterface* s)
	{
		g_stageRank.clear();   // another save: its people get their rank again
		AwwwReset();
		std::scoped_lock l(g_lock);
		g_rels.clear();
		{ std::scoped_lock ll(g_legacyLock); g_legacy.clear(); }
		g_off = false;
		g_rdv = {};
		g_imported = false;
		std::uint32_t type, version, length;
		while (s->GetNextRecordInfo(type, version, length)) {
			if (type == 'RELS') {
				std::uint32_t n = 0, sz = 0;
				s->ReadRecordData(n);
				s->ReadRecordData(sz);
				std::vector<char> buf(sz);
				for (std::uint32_t i = 0; i < n; ++i) {
					RE::FormID id = 0, nid = 0;
					s->ReadRecordData(id);
					s->ReadRecordData(buf.data(), sz);
					Rel r;
					std::memcpy(&r, buf.data(), std::min<std::size_t>(sz, sizeof(Rel)));
					if (r.pers11 != 1) {   // known from 1.0: stays as {he} was
						r.pers11 = 2;
						if (s->ResolveFormID(id, nid)) { std::scoped_lock ll(g_legacyLock); g_legacy.insert(nid); }
					}
					if (s->ResolveFormID(id, nid)) g_rels[nid] = r;
				}
			} else if (type == 'RDVZ') {
				std::uint32_t sz = 0;
				s->ReadRecordData(sz);
				std::vector<char> buf(sz);
				s->ReadRecordData(buf.data(), sz);
				g_rdv = {};   // (1.4) an older save has a shorter record: the new fields start empty
				std::memcpy(&g_rdv, buf.data(), std::min<std::size_t>(sz, sizeof(Rendezvous)));
				RE::FormID nid = 0;
				if (g_rdv.actor && s->ResolveFormID(g_rdv.actor, nid)) g_rdv.actor = nid; else g_rdv = {};
				if (g_rdv.spot && s->ResolveFormID(g_rdv.spot, nid)) g_rdv.spot = nid;
				if (g_rdv.worldOrCell && s->ResolveFormID(g_rdv.worldOrCell, nid)) g_rdv.worldOrCell = nid;
				if (g_rdv.homeCell && s->ResolveFormID(g_rdv.homeCell, nid)) g_rdv.homeCell = nid;
				s->ReadRecordData(g_imported);
			} else if (type == 'HBOF') {
				std::uint8_t off = 0; s->ReadRecordData(off); g_off = off != 0;
				if (g_off) spdlog::info("uninstall: this save was prepared for removing Heartbound - it stays switched off");
			} else if (type == 'HBST') {
				LegendeLoadStories(s);
			}
		}
		spdlog::info("loaded {} relationships, meeting {}", g_rels.size(), g_rdv.active);
	}

	void RevertAll()
	{
		g_stageRank.clear();
		LegendeReset();
		std::scoped_lock l(g_lock);
		g_rels.clear();
		{ std::scoped_lock ll(g_legacyLock); g_legacy.clear(); }
		g_off = false;
		g_rdv = {};
		g_imported = false;
	}
}
