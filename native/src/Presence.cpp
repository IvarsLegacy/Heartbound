// Heartbound - how you come across, like in Fable: next to charm there is menace. Armor, weapons, blood, war paint,
// scars, hair and beast forms make you fearsome. Every person reacts in her own way: the bold are drawn to it,
// the shy shrink back - and the better someone knows you, the less it matters.
#include "HB.h"

#include <filesystem>
#include <fstream>
#include <map>

namespace HB
{
	namespace
	{
		std::string Lower(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }

		bool Kw(RE::TESForm* f, std::string_view kw)
		{
			auto k = f ? f->As<RE::BGSKeywordForm>() : nullptr;
			return k && k->HasKeywordString(kw);
		}

		bool AnyOf(const std::string& s, std::initializer_list<const char*> words)
		{
			for (auto w : words)
				if (s.find(w) != std::string::npos) return true;
			return false;
		}

		// the player's own values per piece (Menu > Your outfit): "Plugin.esp|0x00ABCD" -> attraction, fear
		std::map<std::string, std::pair<int, int>> g_fit;
		bool g_fitLoaded = false;
		// (1.2.5) values other mods (or Heartbound's own files for them) give their pieces: Outfits/*.json
		std::unordered_map<RE::FormID, ItemLook> g_dropLook;

		std::filesystem::path FitPath()
		{
			wchar_t exe[MAX_PATH]{};
			GetModuleFileNameW(nullptr, exe, MAX_PATH);
			return std::filesystem::path(exe).parent_path() / "Data" / "SKSE" / "Plugins" / "Herzensband" / "outfit.ini";
		}
		void FitLoad()
		{
			if (g_fitLoaded) return;
			g_fitLoaded = true;
			std::ifstream f(FitPath());
			std::string line;
			while (std::getline(f, line)) {
				if (line.empty() || line[0] == ';') continue;
				const auto e = line.find('='), c = line.find(',', e);
				if (e == std::string::npos || c == std::string::npos) continue;
				try { g_fit[line.substr(0, e)] = { std::stoi(line.substr(e + 1, c - e - 1)), std::stoi(line.substr(c + 1)) }; } catch (...) {}
			}
		}
		void FitSave()
		{
			std::ofstream f(FitPath(), std::ios::trunc);
			f << "; Heartbound - your own looks per piece: attraction,fear. Edit in game: Heartbound > Your outfit\n";
			for (auto& [k, v] : g_fit) f << k << '=' << v.first << ',' << v.second << '\n';
		}

		// a settlement: town, city, village, inn, house - a drawn blade means something there
		bool InSettlement(RE::PlayerCharacter* p)
		{
			for (auto loc = p->GetCurrentLocation(); loc; loc = loc->parentLoc)
				for (auto kw : { "LocTypeHabitation", "LocTypeCity", "LocTypeTown", "LocTypeSettlement", "LocTypeInn", "LocTypeDwelling", "LocTypeHouse", "LocTypeStore", "LocTypeCastle", "LocTypeTemple" })
					if (loc->HasKeywordString(kw)) return true;
			return false;
		}
	}

	std::string FitKey(RE::TESForm* f)
	{
		if (!f) return "";
		auto file = f->GetFile(0);
		if (!file) return "";
		const RE::FormID local = file->IsLight() ? (f->GetFormID() & 0xFFF) : (f->GetFormID() & 0xFFFFFF);
		char buf[16];
		std::snprintf(buf, sizeof(buf), "0x%06X", local);
		return std::string(file->GetFilename()) + "|" + buf;
	}

	// Fable-style looks of one piece: what Heartbound assumes from its kind and material
	ItemLook AutoLook(RE::TESObjectARMO* o)
	{
		ItemLook l;
		if (!o) return l;
		const bool body = o->HasPartOf(RE::BGSBipedObjectForm::BipedObjectSlot::kBody);
		const std::string n = Lower(o->GetName() ? o->GetName() : "");
		auto fear = [&](int v, const char* why) { if (v > l.fear) { l.fear = v; l.why = why; } };
		// fear: the main piece carries the material, details add their own
		if (body) {
			if (Kw(o, "ArmorMaterialDaedric")) fear(18, "daedric");
			else if (Kw(o, "ArmorMaterialDragonplate") || Kw(o, "ArmorMaterialDragonscale")) fear(10, "dragon bone");
			else if (Kw(o, "ArmorMaterialEbony")) fear(8, "ebony");
			else if (Kw(o, "ArmorMaterialFalmer") || Kw(o, "ArmorMaterialFalmerHardened")) fear(8, "falmer");
			else if (Kw(o, "ArmorDarkBrotherhood")) fear(8, "dark brotherhood");
			if (Kw(o, "ArmorHeavy")) l.fear += 6;
		}
		if (AnyOf(n, { "skull", "bone", "draugr" })) fear(std::max(l.fear, 6), "bones");
		if (n.find("mask") != std::string::npos && !Kw(o, "ArmorJewelry")) fear(std::max(l.fear, 10), "mask");
		else if (Kw(o, "ArmorHelmet")) { l.fear += 3; l.attr -= 2; if (l.why.empty()) l.why = "helmet"; }
		// attraction: fine, elegant or shabby
		if (Kw(o, "ClothingRich")) { l.attr += 4; l.why = l.why.empty() ? "fine clothes" : l.why; }
		if (body && (Kw(o, "ArmorMaterialElven") || Kw(o, "ArmorMaterialElvenGilded") || Kw(o, "ArmorMaterialGlass"))) { l.attr += 3; if (l.why.empty()) l.why = "elegant"; }
		if (Kw(o, "ClothingPoor")) { l.attr -= 4; if (l.why.empty()) l.why = "shabby"; }
		// cheap, crude armor: nobody's idea of dashing
		if (body && (Kw(o, "ArmorMaterialIron") || Kw(o, "ArmorMaterialIronBanded"))) { l.attr -= 3; if (l.why.empty()) l.why = "cheap iron"; }
		if (body && (Kw(o, "ArmorMaterialHide") || Kw(o, "ArmorMaterialStudded"))) { l.attr -= 2; if (l.why.empty()) l.why = "crude hide"; }
		if (body && Kw(o, "ArmorMaterialForsworn")) { l.attr -= 2; l.fear += 4; if (l.why.empty()) l.why = "forsworn"; }

		// (1.2.5) Outfit Recognition Framework (ORF, and its patches for some 200 outfit mods) says what a piece is like
		bool told = false;   // a framework judged it: no guessing from the name
		auto attr = [&](int v, const char* why) { l.attr += v; told = true; if (l.why.empty() || v > 2) l.why = why; };
		auto reveal = [&](int v, const char* why) { if (v > l.reveal) { l.reveal = v; if (l.why.empty() || l.attr <= 2) l.why = why; } told = true; };
		if (Kw(o, "ORF_Classy")) attr(5, "classy");
		if (Kw(o, "ORF_Dress")) attr(2, "a dress");
		if (Kw(o, "ORF_Gold") || Kw(o, "ORF_Silver")) attr(1, "gleaming");
		if (Kw(o, "ORF_Scruffy")) attr(-4, "scruffy");
		if (Kw(o, "ORF_Intimidating")) { fear(std::max(l.fear, 8), "intimidating"); told = true; }
		if (Kw(o, "ORF_Sturdy")) l.fear += 2;
		if (Kw(o, "ORF_Tight")) reveal(2, "tight");
		if (Kw(o, "ORF_Cleavage") || Kw(o, "ORF_ShortSkirt")) reveal(4, "revealing");
		if (Kw(o, "ORF_Inappropriate") || Kw(o, "ORF_OutOfPlace")) reveal(4, "out of place");
		if (Kw(o, "ORF_Revealing") || Kw(o, "ORF_Transparent")) reveal(6, "revealing");
		if (Kw(o, "ORF_Underwear") || Kw(o, "ORF_Bra")) reveal(8, "underwear");
		if (Kw(o, "ORF_NearlyNaked")) reveal(9, "nearly naked");
		// the keywords other frameworks put on revealing outfits (SexLab Aroused, armor packs)
		if (Kw(o, "SLA_ArmorPretty")) attr(3, "pretty");
		if (Kw(o, "SLA_ArmorSpendex") || Kw(o, "SLA_MicroHotPants")) reveal(5, "revealing");
		if (Kw(o, "SLA_ArmorHalfNaked") || Kw(o, "SLA_HalfNakedBikini") || Kw(o, "SLA_ArmorTransparent") || Kw(o, "SLA_ArmorLewdLeotard") || Kw(o, "EroticArmor")) reveal(7, "revealing");
		if (Kw(o, "SLA_Lingerie") || Kw(o, "SLA_PastiesNipple") || Kw(o, "SLA_Bra") || Kw(o, "SLA_PantiesNormal") || Kw(o, "SOS_Underwear") || Kw(o, "ArmorTypeUnderwears")) reveal(8, "underwear");
		// no framework: the name gives it away (English names - ORF and the files in Outfits/ work in every language)
		if (!told) {
			if (AnyOf(n, { "bikini", "lingerie", "skimpy", "revealing", "underwear", "panties", "thong", "pasties" })) reveal(8, "revealing");
			else if (AnyOf(n, { "nightgown", "night gown", "corset", "bodice", "sheer" })) reveal(4, "revealing");
		}
		// clothes, not armor: a fine dress or a good suit draws more eyes than any armor
		const bool clothes = Kw(o, "ArmorClothing") || (!Kw(o, "ArmorHeavy") && !Kw(o, "ArmorLight"));
		if (body && clothes) {
			if (!told) {
				if (AnyOf(n, { "gown", "silk", "velvet", "satin", "noble", "royal", "regal", "elegant", "courtly", "finery", "aristocrat", "lace", "ball dress",
				               "evening dress", "lady's", "suit", "doublet", "tailcoat", "waistcoat", "formal", "gentleman", "tuxedo" }))
					{ if (l.attr < 5) { l.attr = 5; l.why = "elegant"; } }
				else if (AnyOf(n, { "dress", "fine clothes", "fine robes", "coat", "jacket", "vest" })) { if (l.attr < 3) { l.attr = 3; l.why = "well dressed"; } }
				else if (AnyOf(n, { "rags", "ragged", "tattered", "beggar", "torn" })) { if (l.attr > -4) { l.attr = -4; l.why = "shabby"; } }
			}
			if (l.attr == 0 && !Kw(o, "ClothingPoor")) { l.attr = 2; if (l.why.empty()) l.why = "clothes, not armor"; }
		}
		l.attr = std::clamp(l.attr, -10, 10);
		return l;
	}

	ItemLook Look(RE::TESObjectARMO* o, bool* own)
	{
		FitLoad();
		const auto key = FitKey(o);
		if (auto it = g_fit.find(key); !key.empty() && it != g_fit.end()) {
			if (own) *own = true;
			ItemLook l = o ? (g_dropLook.contains(o->GetFormID()) ? g_dropLook[o->GetFormID()] : AutoLook(o)) : ItemLook{};
			l.attr = it->second.first; l.fear = it->second.second; l.why = "your value";   // the skin it shows stays as it is
			return l;
		}
		if (own) *own = false;
		if (o) if (auto it = g_dropLook.find(o->GetFormID()); it != g_dropLook.end()) return it->second;   // (1.2.5) Outfits/*.json
		return AutoLook(o);
	}

	void SetLook(RE::TESObjectARMO* o, int attr, int fear)
	{
		FitLoad();
		const auto key = FitKey(o);
		if (key.empty()) return;
		g_fit[key] = { std::clamp(attr, -10, 10), std::clamp(fear, 0, 30) };
		FitSave();
	}
	void ResetLook(RE::TESObjectARMO* o)
	{
		FitLoad();
		g_fit.erase(FitKey(o));
		FitSave();
	}

	std::vector<RE::TESObjectARMO*> WornPieces()
	{
		std::vector<RE::TESObjectARMO*> out;
		auto p = RE::PlayerCharacter::GetSingleton();
		if (!p) return out;
		for (auto& [obj, data] : p->GetInventory())
			if (obj && data.second && data.second->IsWorn() && obj->IsArmor())
				if (auto a = obj->As<RE::TESObjectARMO>(); a && a->GetName() && *a->GetName()) out.push_back(a);
		return out;
	}

	void SetDropLook(RE::FormID id, const ItemLook& l) { g_dropLook[id] = l; }

	// (1.2.5) how much skin you show: the most revealing piece counts - and nothing on the body is all of it
	int Revealing()
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		if (!p) return 0;
		if (!p->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody)) return 10;
		int r = 0;
		for (auto o : WornPieces()) r = std::max(r, Look(o).reveal);
		return std::clamp(r, 0, 10);
	}

	// what this person thinks of it: desire and nature draw some in, put others off - and a temple or a court is no place for it
	float RevealTaste(RE::Actor* a)
	{
		if (!a) return 0.0f;
		const auto t = GetTraits(a);
		float v = (t.libido - 50) / 50.0f * 0.5f;
		switch (t.pers) {
		case kPassionate: v += 0.35f; break;
		case kPlayful: v += 0.25f; break;
		case kBold: v += 0.2f; break;
		case kFickle: v += 0.15f; break;
		case kInfatuated: case kDomineering: v += 0.1f; break;
		case kShy: v -= 0.45f; break;
		case kAloof: v -= 0.25f; break;
		case kDevoted: v -= 0.2f; break;
		case kProud: case kRomantic: v -= 0.15f; break;
		case kGuilt: case kClingy: v -= 0.1f; break;
		default: break;
		}
		if (!InterestAllowed(a)) v = std::min(v, 0.0f) - 0.15f;   // not drawn to you that way: at best it does nothing for {him}
		auto p = RE::PlayerCharacter::GetSingleton();
		for (auto loc = p ? p->GetCurrentLocation() : nullptr; loc; loc = loc->parentLoc) {
			if (loc->HasKeywordString("LocTypeTemple") || loc->HasKeywordString("LocTypeCastle")) { v -= 0.35f; break; }
			if (loc->HasKeywordString("LocTypeInn")) { v += 0.1f; break; }
		}
		return std::clamp(v, -1.0f, 1.0f);
	}

	// what it does to attraction: strongest with strangers; someone who knows you well hardly minds either way
	float RevealEffect(RE::Actor* a, const Rel* r)
	{
		const int rv = Revealing();
		if (rv <= 0 || !a) return 0.0f;
		float familiar = 0.0f;
		if (r) familiar = std::clamp(r->together / 20.0f + r->aff / 150.0f + (r->stage >= kPartner ? 0.4f : 0.0f), 0.0f, 1.0f);
		return rv * RevealTaste(a) * 1.2f * (1.0f - 0.6f * familiar);
	}

	int OutfitAttraction()
	{
		int sum = 0;
		for (auto o : WornPieces()) sum += Look(o).attr;
		return std::clamp(sum, -15, 15);
	}

	// the player's hair: 0 = nothing special, 1 = well kept, 2 = wild, 3 = shaven
	int HairStyle()
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		auto npc = p ? p->GetActorBase() : nullptr;
		auto hair = npc ? npc->GetCurrentHeadPartByType(RE::BGSHeadPart::HeadPartType::kHair) : nullptr;
		if (!hair) return 3;
		const std::string id = Lower(hair->GetFormEditorID() ? hair->GetFormEditorID() : "");
		if (AnyOf(id, { "bald", "shaved", "shaven", "nohair" })) return 3;
		if (AnyOf(id, { "mohawk", "mohican", "dread", "wild", "spiky", "spike", "warrior", "viking", "messy", "feral" })) return 2;
		if (AnyOf(id, { "braid", "bun", "ponytail", "long", "noble", "elegant", "curl", "wavy", "updo", "bob", "sleek" })) return 1;
		return 0;
	}

	RE::FormID HairId()
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		auto npc = p ? p->GetActorBase() : nullptr;
		auto hair = npc ? npc->GetCurrentHeadPartByType(RE::BGSHeadPart::HeadPartType::kHair) : nullptr;
		return hair ? hair->GetFormID() : 1;
	}

	bool HelmetOn()
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		if (!p) return false;
		auto h = p->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kHead);
		if (!h) h = p->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kHair);
		return h && Kw(h, "ArmorHelmet");
	}

	float Menace(std::vector<std::pair<std::string, int>>* parts, RE::Actor* viewer)
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		if (!p) return 0;
		float total = 0;
		auto add = [&](const char* what, float v) {
			total += v;
			if (parts && std::lround(v) != 0) parts->emplace_back(what, static_cast<int>(std::lround(v)));
		};
		// a beast form says it all
		const std::string race = Lower(p->GetRace() && p->GetRace()->GetFormEditorID() ? p->GetRace()->GetFormEditorID() : "");
		if (AnyOf(race, { "werewolfbeast", "vampirebeast" })) add("Beast form", 70);
		else if (p->GetRace() && Kw(p->GetRace(), "Vampire")) add("Vampire's pallor", 8);
		// what you wear: every piece has its looks (automatic, or your own value)
		for (auto o : WornPieces()) {
			const auto l = Look(o);
			if (l.fear <= 0) continue;
			add(o->GetName(), static_cast<float>(l.fear));
		}
		// a drawn blade frightens only where people live, out of a fight - and never the companion at your side
		if (p->AsActorState() && p->AsActorState()->IsWeaponDrawn() && !p->IsInCombat() && InSettlement(p) && !(viewer && viewer->IsPlayerTeammate()))
			add("Weapon drawn in town", 15);
		if (auto w = p->GetEquippedObject(false); w && Kw(w, "WeapMaterialDaedric")) add("Daedric blade", 6);
		// face and body
		if (Bloody(p)) add("Covered in blood", 10);
		// (1.2.6) Nexus: "war paint and scars switched off in RaceMenu (also after loading a preset) still count".
		// Only what really shows on your face counts now: a paint layer with real opacity and a texture, a scar that is in your face.
		float paint = 0;
		const char* paintName = nullptr;
		std::string diag;
		for (auto t : p->GetPlayerRuntimeData().tintMasks) {
			if (!t || t->type != RE::TintMask::Type::kWarPaint) continue;
			const std::string tex = t->texture ? Lower(t->texture->textureName.c_str()) : "";
			diag += std::format("paint '{}' alpha {:.2f} color-alpha {}; ", tex, t->alpha, t->color.alpha);
			const float opacity = t->alpha;   // color-alpha only logged: whether Skyrim fills it is unknown yet
			if (opacity < 0.2f || tex.empty() || tex.find("blank") != std::string::npos || tex.find("none") != std::string::npos) continue;
			if (tex.find("skull") != std::string::npos) { paint = 10; paintName = "Skull paint"; }
			else if (paint < 5) { paint = 5; paintName = "War paint"; }
		}
		auto scar = p->GetActorBase() ? p->GetActorBase()->GetCurrentHeadPartByType(RE::BGSHeadPart::HeadPartType::kScar) : nullptr;
		bool scarShows = scar != nullptr;
		if (scar && p->Get3D(false)) {   // the face is there: the scar must be in it (a preset can leave the record behind without the mesh)
			auto obj = p->GetHeadPartObject(RE::BGSHeadPart::HeadPartType::kScar);
			scarShows = obj && !obj->GetAppCulled();
		}
		// face paint and makeup mods put their paints into the scar slot too (tested 27.12.: "00DZ_FemalePaint006" read as Scars).
		// What sits there counts by what it is: a scar, war paint - or makeup, which frightens nobody.
		const char* slot = "-";
		if (scar && scarShows) {
			// the name says most (the paint mods keep their meshes in the scars folder, so the path alone would say "scar")
			const std::string name = Lower(scar->GetFormEditorID() ? scar->GetFormEditorID() : "");
			const std::string mdl = Lower(scar->GetModel() ? scar->GetModel() : "");
			const auto painted = [](const std::string& s) { return AnyOf(s, { "paint", "makeup", "make-up", "tattoo", "blush", "lipstick", "eyeliner", "eyeshadow", "freckle", "mascara", "rouge", "cosmetic" }); };
			const auto scarred = [](const std::string& s) { return AnyOf(s, { "scar", "gash", "wound", "scratch", "claw", "burn", "slash", "stitch", "marksmale", "marksfemale" }); };
			const bool isPaint = painted(name) || (!scarred(name) && painted(mdl));
			const std::string both = name + " " + mdl;
			if (isPaint && AnyOf(both, { "skull" })) { slot = "skull paint"; if (paint < 10) { paint = 10; paintName = "Skull paint"; } }
			else if (isPaint && AnyOf(both, { "warpaint", "war paint", "war_paint", "tribal" })) { slot = "war paint"; if (paint < 5) { paint = 5; paintName = "War paint"; } }
			else if (isPaint) slot = "makeup (not counted)";
			else { slot = "scar"; add("Scars", 4); }   // a scar, or a part nobody named: it counts as before
		}
		if (paintName) add(paintName, paint);
		diag += std::format("scar slot {} shows {} -> {}", scar ? scar->GetFormEditorID() : "-", scarShows, slot);
		static std::mutex diagLock;
		static std::string lastDiag;
		if (std::scoped_lock dl(diagLock); diag != lastDiag) { lastDiag = diag; spdlog::info("looks read: {}", diag); }   // once per change
		add("Battle-hardened", std::min(8.0f, static_cast<float>(p->GetLevel()) * 0.15f));
		return std::clamp(total, 0.0f, 100.0f);
	}

	// how this person takes your menace: positive = drawn to it, negative = put off
	float MenaceTaste(int pers)
	{
		switch (pers) {
		case kBold: return 0.30f;
		case kPassionate: return 0.15f;
		case kProud: return 0.05f;
		case kCommanding: return 0.20f;
		case kDomineering: return 0.25f;
		case kClingy: return -0.25f;
		case kFickle: return 0.10f;
		case kAloof: return 0.05f;
		case kGuilt: return -0.15f;
		case kInfatuated: return 0.0f;
		case kPlayful: return -0.05f;
		case kDevoted: return -0.10f;
		case kRomantic: return -0.15f;
		case kShy: return -0.35f;
		default: return 0.0f;
		}
	}

	// ------------------------------------------------------------------ taste in armor: the material divides opinions
	namespace
	{
		struct StyleDef { const char* name; std::initializer_list<const char*> kws; };
		const StyleDef kStyles[] = {
			{ "", {} },
			{ "Dwemer", { "ArmorMaterialDwarven" } },
			{ "Elven", { "ArmorMaterialElven", "ArmorMaterialElvenGilded" } },
			{ "Glass", { "ArmorMaterialGlass" } },
			{ "Daedric", { "ArmorMaterialDaedric" } },
			{ "Orcish", { "ArmorMaterialOrcish" } },
			{ "Nordic", { "DLC2ArmorMaterialNordicHeavy", "DLC2ArmorMaterialNordicLight", "ArmorMaterialSteelPlate" } },
			{ "Imperial", { "ArmorMaterialImperialHeavy", "ArmorMaterialImperialLight", "ArmorMaterialImperialStudded" } },
			{ "Stormcloak", { "ArmorMaterialStormcloak", "ArmorMaterialBearStormcloak" } },
			{ "Thieves' Guild", { "ArmorMaterialThievesGuild", "ArmorMaterialThievesGuildLeader", "ArmorNightingale" } },
			{ "Ebony", { "ArmorMaterialEbony" } },
			{ "Dragon", { "ArmorMaterialDragonplate", "ArmorMaterialDragonscale" } },
			{ "Stalhrim", { "DLC2ArmorMaterialStalhrimHeavy", "DLC2ArmorMaterialStalhrimLight" } },
		};
		enum { kStNone, kStDwemer, kStElven, kStGlass, kStDaedric, kStOrcish, kStNordic, kStImperial, kStStorm, kStThief, kStEbony, kStDragon, kStStalhrim, kStCount };

		// what each personality tends to think of a style (-1..1), before her own taste
		float StyleBias(int pers, int st)
		{
			switch (pers) {
			case kProud: return st == kStElven || st == kStGlass || st == kStImperial || st == kStDragon ? 0.4f : st == kStOrcish || st == kStThief ? -0.4f : 0.0f;
			case kBold: return st == kStOrcish || st == kStDaedric || st == kStNordic || st == kStDragon ? 0.4f : st == kStElven ? -0.2f : 0.0f;
			case kRomantic: return st == kStElven || st == kStGlass || st == kStStalhrim ? 0.4f : st == kStDaedric || st == kStOrcish ? -0.4f : 0.0f;
			case kShy: return st == kStDaedric || st == kStDragon || st == kStOrcish ? -0.5f : st == kStElven ? 0.2f : 0.0f;
			case kPlayful: return st == kStThief || st == kStGlass || st == kStDwemer ? 0.3f : 0.0f;
			case kClingy: return st == kStElven || st == kStStalhrim ? 0.2f : st == kStDaedric || st == kStOrcish ? -0.3f : 0.0f;
			case kDevoted: return st == kStNordic || st == kStImperial || st == kStStorm ? 0.2f : st == kStThief || st == kStDaedric ? -0.3f : 0.0f;
			case kPassionate: return st == kStDaedric || st == kStDragon || st == kStGlass ? 0.3f : 0.0f;
			default: return 0.0f;
			}
		}
		std::uint64_t Hash(std::uint64_t x) { x ^= x >> 33; x *= 0xff51afd7ed558ccdull; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ull; x ^= x >> 33; return x; }
	}

	int ArmorStyle(std::string* name)
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		auto body = p ? p->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody) : nullptr;
		if (!body) return kStNone;
		for (int st = 1; st < kStCount; ++st)
			for (auto kw : kStyles[st].kws)
				if (Kw(body, kw)) { if (name) *name = kStyles[st].name; return st; }
		return kStNone;
	}

	// her taste in your armor: -1 can't stand it .. +1 loves it
	float StyleTaste(RE::Actor* a, int st)
	{
		if (!a || st == kStNone) return 0.0f;
		float t = (static_cast<float>(Hash(static_cast<std::uint64_t>(a->GetFormID()) * 131ull + st) % 1000) / 1000.0f - 0.5f) * 1.2f;   // her own taste
		t += StyleBias(GetTraits(a).pers, st);
		// the civil war: the other side's colors are an insult
		static auto imp = RE::TESForm::LookupByID<RE::TESFaction>(0x0002BF9A);
		static auto sons = RE::TESForm::LookupByID<RE::TESFaction>(0x0002BF9B);
		const bool isImp = imp && a->IsInFaction(imp), isSons = sons && a->IsInFaction(sons);
		if (st == kStImperial) t += isImp ? 0.7f : isSons ? -1.2f : 0.0f;
		if (st == kStStorm) t += isSons ? 0.7f : isImp ? -1.2f : 0.0f;
		return std::clamp(t, -1.0f, 1.0f);
	}

	float StyleEffect(RE::Actor* a, const Rel* r)
	{
		const int st = ArmorStyle();
		if (st == kStNone) return 0.0f;
		float familiar = 0.0f;
		if (r) familiar = std::clamp(r->together / 20.0f + r->aff / 150.0f + (r->stage >= kPartner ? 0.4f : 0.0f), 0.0f, 1.0f);
		return StyleTaste(a, st) * 7.0f * (1.0f - 0.7f * familiar);
	}

	std::string StyleOpinion(RE::Actor* a)
	{
		std::string name;
		const int st = ArmorStyle(&name);
		if (st == kStNone) return "";
		const float t = StyleTaste(a, st);
		const char* tmpl = t >= 0.5f ? "{n} loves your {0} armor." : t >= 0.15f ? "{n} likes your {0} armor." : t > -0.15f ? "{n} doesn't mind your {0} armor." :
		                   t > -0.5f ? "{n} doesn't care for your {0} armor." : "{n} can't stand your {0} armor.";
		return Fill(Tf(tmpl, { Tr(name) }), a);
	}

	// what it does to attraction: strongest with strangers, fading as she gets to know you
	float MenaceEffect(RE::Actor* a, const Rel* r)
	{
		const float m = Menace(nullptr, a);
		if (m < 1.0f) return 0.0f;
		float familiar = 0.0f;
		if (r) familiar = std::clamp(r->together / 20.0f + r->aff / 150.0f + (r->stage >= kPartner ? 0.4f : 0.0f), 0.0f, 1.0f);
		return m * MenaceTaste(GetTraits(a).pers) * 0.4f * (1.0f - 0.8f * familiar);
	}

	// partners notice a new hairstyle
	bool NoticeHair(RE::Actor* a, Rel& r)
	{
		const RE::FormID now = HairId();
		if (r.lastHair == 0) { r.lastHair = now; return false; }
		if (r.lastHair == now) return false;
		r.lastHair = now;
		const int style = HairStyle();
		static const std::vector<const char*> nice = { "You changed your hair. It suits you.", "New hair? I like it. A lot." };
		static const std::vector<const char*> wild = { "Your hair… that's certainly bold.", "Did you lose a fight with a sabre cat, or is that on purpose?" };
		static const std::vector<const char*> shaven = { "Where did all your hair go?", "Shaved it all off? Let me feel… hm. Not bad." };
		const auto& pool = style == 2 ? wild : style == 3 ? shaven : nice;
		const auto t = GetTraits(a);
		Quote(a, Pick(pool), 1);
		Face(a, style == 2 && t.pers == kShy ? "puzzled" : "smile", 5);
		spdlog::info("{} noticed the new hairstyle (style {})", Name(a), style);
		return true;
	}

	// which voices do the women you could fall for actually have? (named, adult, humanoid, not old) - logged once at start
	void VoiceCensus()
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		if (!dh) return;
		std::map<std::string, int> count;
		std::map<std::string, std::string> example;
		int total = 0;
		for (auto npc : dh->GetFormArray<RE::TESNPC>()) {
			if (!npc || !npc->IsFemale() || !npc->IsUnique() || !npc->GetName() || !*npc->GetName()) continue;
			auto race = npc->GetRace();
			if (!race || race->IsChildRace() || !race->HasKeywordString("ActorTypeNPC")) continue;
			auto vt = npc->GetVoiceType();
			if (!vt) continue;
			std::string id = vt->GetFormEditorID() && *vt->GetFormEditorID() ? vt->GetFormEditorID() : "";
			if (id.empty()) { char b[16]; std::snprintf(b, sizeof(b), "%08X", vt->GetFormID()); id = b; }
			const std::string low = Lower(id);
			if (low.find("old") != std::string::npos || low.find("child") != std::string::npos) continue;
			++count[id];
			++total;
			if (!example.contains(id)) example[id] = npc->GetName();
			else if (example[id].size() < 60) example[id] += ", " + std::string(npc->GetName());
		}
		std::vector<std::pair<std::string, int>> v(count.begin(), count.end());
		std::ranges::sort(v, [](auto& x, auto& y) { return x.second > y.second; });
		spdlog::info("voice census: {} named adult women", total);
		for (auto& [id, n] : v) spdlog::info("voice census: {:4} {} ({})", n, id, example[id]);
	}
}
