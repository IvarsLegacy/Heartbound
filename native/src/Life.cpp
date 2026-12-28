// Herzensband - life together: "follow me" for anyone (Fable style, she decides), "live with me",
// her home in YOUR house (auto-detected player homes, any mod house), bedroom and kitchen shown by you,
// her own daily routine from that (packages in HB_LifeQuest), and her real job 8-16 if she has one.
#include "HB.h"

#include <atomic>
#include <chrono>

namespace HB
{
	std::atomic<bool> g_lifeResync{ true };
	std::atomic<RE::FormID> g_holdId{ 0 };
	std::chrono::steady_clock::time_point g_holdSince{};
	std::atomic<RE::FormID> g_lockedId{ 0 };
	namespace
	{
		float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
		bool HasKw(RE::TESForm* f, RE::FormID kw)
		{
			auto k = RE::TESForm::LookupByID<RE::BGSKeyword>(kw);
			auto kf = f ? f->As<RE::BGSKeywordForm>() : nullptr;
			return k && kf && kf->HasKeyword(k);
		}
		bool LocIsPlayerHome(RE::BGSLocation* loc)
		{
			for (int i = 0; loc && i < 4; ++i, loc = loc->parentLoc)
				if (HasKw(loc, 0x000FC1A3)) return true;   // LocTypePlayerHouse
			return false;
		}
		int FreeResSlot(RE::FormID self)
		{
			bool used[8]{};
			for (auto& [id, r] : AllRels())
				if (id != self && r->resSlot >= 0 && r->resSlot < 8 && r->lifeState >= 2) used[r->resSlot] = true;
			for (int i = 0; i < 8; ++i) if (!used[i]) return i;
			return -1;
		}
	}

	// a player home: Hearthfire/vanilla houses carry LocTypePlayerHouse, mod houses usually belong to you (owner = player / PlayerFaction)
	bool IsPlayerHome(RE::TESObjectCELL* c)
	{
		if (!c || !c->IsInteriorCell()) return false;
		if (LocIsPlayerHome(c->GetLocation())) return true;
		if (auto owner = c->GetOwner()) {
			const auto id = owner->GetFormID();
			if (id == 0x7 || id == 0xDB1) return true;   // the player / PlayerFaction
		}
		// a house with a bed that belongs to you
		bool mine = false;
		c->ForEachReference([&](RE::TESObjectREFR* ref) {
			auto base = ref ? ref->GetBaseObject() : nullptr;
			if (base && base->Is(RE::FormType::Furniture) && std::string_view(base->GetName()).find("Bed") != std::string_view::npos) {
				if (auto o = ref->GetOwner(); o && (o->GetFormID() == 0x7 || o->GetFormID() == 0xDB1)) { mine = true; return RE::BSContainer::ForEachResult::kStop; }
			}
			return RE::BSContainer::ForEachResult::kContinue;
		});
		return mine;
	}

	// "bed": prefers a double bed, "kitchen": a cooking pot or spit - the one nearest to where you stand
	RE::TESObjectREFR* FindHomeSpot(RE::TESObjectCELL* c, const char* kind, RE::NiPoint3 from, const std::vector<RE::FormID>* skip)
	{
		if (!c) return nullptr;
		const std::string want = kind;
		RE::TESObjectREFR* best = nullptr;
		float bestScore = 1e9f;
		c->ForEachReference([&](RE::TESObjectREFR* ref) {
			auto base = ref ? ref->GetBaseObject() : nullptr;
			if (!base || !base->Is(RE::FormType::Furniture) || ref->IsDisabled()) return RE::BSContainer::ForEachResult::kContinue;
			if (skip && std::find(skip->begin(), skip->end(), ref->GetFormID()) != skip->end()) return RE::BSContainer::ForEachResult::kContinue;
			std::string n = base->GetName();
			std::string ed = base->GetFormEditorID() ? base->GetFormEditorID() : "";
			for (auto& ch : n) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
			for (auto& ch : ed) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
			auto tm = base->As<RE::TESModel>();
			std::string mp = tm && tm->GetModel() ? tm->GetModel() : "";   // editor IDs are gone at runtime - the mesh path still says what it is
			for (auto& ch : mp) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
			if (mp.find("coffin") != std::string::npos) return RE::BSContainer::ForEachResult::kContinue;
			float score = ref->GetPosition().GetDistance(from);
			if (want == "bed") {
				if (n.find("bed") == std::string::npos && ed.find("bed") == std::string::npos) return RE::BSContainer::ForEachResult::kContinue;
				if (n.find("coffin") != std::string::npos || ed.find("coffin") != std::string::npos || ed.find("vampire") != std::string::npos) return RE::BSContainer::ForEachResult::kContinue;   // a vampire coffin is no bed for two
				if (n.find("roll") != std::string::npos || ed.find("child") != std::string::npos) score += 3000.0f;   // bedrolls and children's beds last
				if (ed.find("double") != std::string::npos || n.find("double") != std::string::npos) score -= 2000.0f;
			} else if (want == "kitchen") {
				if (!HasKw(base, 0x000A5CB3) && n.find("cooking") == std::string::npos && n.find("spit") == std::string::npos && ed.find("cook") == std::string::npos)
					return RE::BSContainer::ForEachResult::kContinue;   // CraftingCookpot
			} else return RE::BSContainer::ForEachResult::kStop;
			if (score < bestScore) { bestScore = score; best = ref; }
			return RE::BSContainer::ForEachResult::kContinue;
		});
		return best;
	}

	// someone with a real place in the world (a shopkeeper, the jarl, a smith…) keeps working: from the base game, essential or with a job
	bool HasRealJob(RE::Actor* a)
	{
		auto npc = a ? a->GetActorBase() : nullptr;
		if (!npc) return false;
		auto file = npc->GetFile(0);
		const std::string_view fn = file ? file->GetFilename() : "";
		const bool vanilla = fn == "Skyrim.esm" || fn == "Dawnguard.esm" || fn == "HearthFires.esm" || fn == "Dragonborn.esm" || fn == "Update.esm";
		if (!vanilla) return false;
		bool job = npc->IsEssential();
		for (auto& fr : npc->factions) {
			if (!fr.faction) continue;
			const char* ed = fr.faction->GetFormEditorID();
			if (ed && (std::string_view(ed).starts_with("Job") || std::string_view(ed).find("Vendor") != std::string_view::npos)) job = true;
			if (fr.faction->IsVendor()) job = true;
		}
		return job;
	}

	// "follow", "unfollow", "movein", "home_here", "home_bed", "home_kitchen", "home_done", "job", "moveout"
	// returns 1 = yes (Papyrus does the AI part), 0 = she says no, -1 = not possible
	int LifeAttempt(RE::Actor* a, Rel& r, const std::string& what)
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		const auto t = GetTraits(a);
		const bool partner = r.stage >= kPartner;
		if (what == "follow") {
			if (r.lifeState == 1 || r.lifeState == 2 || r.outWithYou) { Toast(Tf("{0} is already with you.", { Name(a) }), 0); return -1; }
			// anyone may say yes - she decides: friendship, love and her nature
			float chance = 10.0f + r.aff * 0.6f + r.trust * 0.3f + (partner ? 40.0f : 0.0f);
			if (t.pers == kShy) chance -= 10.0f;
			if (t.pers == kBold || t.pers == kPlayful) chance += 10.0f;
			if (r.stage < kAcquaint) chance -= 15.0f;
			const bool ok = Rand01() * 100.0f < Clamp(chance, 3.0f, 99.0f);
			if (ok) {
				if (r.lifeState != 3) r.lifeState = 1;
				else r.outWithYou = true;   // she lives with you and comes along - home again when you send her
				r.homeSetup = 0;
				Quote(a, partner ? "Wherever you go, love." : t.pers == kShy ? "A-alright… lead the way." : "Lead on. I'll keep up.", 1);
				Face(a, "smile", 4);
			} else {
				Quote(a, t.pers == kProud ? "Follow you? I have my own affairs, thank you." : "Sorry, I can't just leave right now.", 2);
			}
			spdlog::info("life: follow {} chance {:.0f} -> {}", Name(a), chance, ok);
			return ok ? 1 : 0;
		}
		if (what == "unfollow") {
			if (r.lifeState == 1) r.lifeState = 0;
			r.outWithYou = false;
			if (r.lifeState == 2 && r.homeSetup == 0) r.lifeState = 0;   // she never got her home
			Quote(a, r.lifeState == 3 ? "I'll head home then. Don't be long." : "Alright. You know where to find me.", 1);
			spdlog::info("life: {} stops following (state {})", Name(a), r.lifeState);
			return 1;
		}
		if (what == "movein") {
			if (r.lifeState >= 2) { Toast(Tf("{0} already lives with you.", { Name(a) }), 0); return -1; }
			// (1.1) close friends may move in too - as friends, with a bed of their own
			if (r.friendMode && r.fLevel < 2) { Toast(Fill("Only close friends move in with you. Your friendship with {n} has to grow first.", a), 0); return -1; }
			if (!r.friendMode && (!InterestAllowed(a) || r.stage < kSmitten)) { Toast(Fill("{He} doesn't feel that close to you yet.", a), 0); return -1; }
			if (Spouse(a)) { { auto sp = Spouse(a); Quote(a, sp && sp->GetSex() != RE::SEX::kFemale ? "I have a husband. You know I can't." : "I have a wife. You know I can't.", 2); } return 0; }
			if (FreeResSlot(a->GetFormID()) < 0) { Toast("Your home is full - eight is the most.", 0); return -1; }
			float chance = 15.0f + r.aff * 0.5f + r.trust * 0.4f + (partner ? 35.0f : 0.0f) + (r.friendMode ? r.fBond * 0.3f : 0.0f);
			if (t.pers == kShy) chance -= 15.0f;
			if (t.pers == kDevoted || t.pers == kInfatuated || t.pers == kRomantic) chance += 15.0f;
			if (t.pers == kProud) chance -= 10.0f;
			const bool ok = Rand01() * 100.0f < Clamp(chance, 3.0f, 99.0f);
			if (ok) {
				r.lifeState = 2;
				r.homeSetup = 0;
				r.keepsJob = HasRealJob(a) ? 1 : 0;
				if (r.friendMode) Quote(a, r.keepsJob ? "Move in with you? As friends - why not! I'll keep my work by day. I'll need a bed of my own, mind." : "Move in with you? Ha - as friends, yes! Just give me a bed of my own.", 6);
				else Quote(a, r.keepsJob ? "Live with you? Yes! I'll keep my work by day - but the evenings are ours. Show me our home." : "Live with you? Yes… yes! Show me our home.", 1);
				Face(a, "happy", 6);
				r.aff = Clamp(r.aff + 5.0f, 0.0f, 100.0f);
			} else {
				Quote(a, t.pers == kShy ? "That's… a big step. Give me a little more time?" : "Not yet. Ask me again another day.", 2);
			}
			spdlog::info("life: move in {} chance {:.0f} -> {} (keeps job {})", Name(a), chance, ok, r.keepsJob);
			return ok ? 1 : 0;
		}
		if (what == "relocate") {
			// "Let's move house": she already lives with you and stands with you in another house of yours
			auto c = p ? p->GetParentCell() : nullptr;
			if (r.lifeState != 3) return -1;
			if (!c || !c->IsInteriorCell() || c->GetFormID() == r.homeCell) { Toast(Fill("Take {him} inside the house you want to live in.", a), 0); return -1; }
			if (a->GetParentCell() != c) { Toast(Fill("{He} has to be here with you.", a), 0); return -1; }
			float chance = 35.0f + r.aff * 0.4f + r.trust * 0.3f + (partner ? 20.0f : 0.0f);
			if (t.pers == kDevoted || t.pers == kInfatuated || t.pers == kRomantic || t.pers == kPlayful) chance += 15.0f;
			if (t.pers == kProud || t.pers == kShy) chance -= 10.0f;
			const bool ok = Rand01() * 100.0f < Clamp(chance, 5.0f, 99.0f);
			spdlog::info("life: {} - move house to '{}' chance {:.0f} -> {}", Name(a), c->GetFullName(), chance, ok);
			if (!ok) {
				Quote(a, t.pers == kShy ? "Leave our home? I… I'm just getting used to it. Not yet, please." :
				         t.pers == kProud ? "I've only just made our house a home. Ask me again when you mean it." : "Move again? Not now. Give me a little time.", 2);
				return 0;
			}
			Quote(a, t.pers == kPlayful ? "A new house? Ha! Let's see if it's got a bigger bed." :
			         t.pers == kShy ? "A new home… with you? Alright. Show me where everything is." :
			         t.pers == kProud ? "Hm. It'll do - once I've put things where they belong." : "A fresh start, the two of us. I'd like that.", 1);
			r.lifeState = 2;
			r.homeSetup = 0;
			r.outWithYou = false;
			return LifeAttempt(a, r, "home_here");
		}
		if (what == "home_here") {
			auto c = p ? p->GetParentCell() : nullptr;
			if (r.lifeState != 2) return -1;
			if (!c || !c->IsInteriorCell()) { Toast(Fill("Show {him} the inside of your house.", a), 0); return -1; }
			if (a->GetParentCell() != c) { Toast(Fill("{He} has to be here with you.", a), 0); return -1; }
			if (!IsPlayerHome(c)) {
				// not obviously yours: she still trusts you, but says so
				Quote(a, "This is yours? …Alright, if you say so.", 1);
			}
			const int slot = FreeResSlot(a->GetFormID());
			if (slot < 0) return -1;
			r.resSlot = slot;
			r.homeCell = c->GetFormID();
			r.homeSetup = 1;
			auto bed = FindHomeSpot(c, "bed", p->GetPosition());
			auto kitchen = FindHomeSpot(c, "kitchen", p->GetPosition());
			r.homeBed = (bed && !r.friendMode) ? bed->GetFormID() : 0;   // a friend doesn't just take a bed - you show {him} one of {his} own
			r.homeKitchen = kitchen ? kitchen->GetFormID() : 0;
			Quote(a, r.friendMode ? "Nice place. So - where do I sleep? A bed of my own, please. And where's the kitchen?" : "So this is home… it's lovely. Where do we sleep? And where's the kitchen? Show me.", r.friendMode ? 6 : 1);
			Face(a, "happy", 5);
			auto bm = bed && bed->GetBaseObject() ? bed->GetBaseObject()->As<RE::TESModel>() : nullptr;
			spdlog::info("life: {} home in '{}' slot {} - found bed {:08X} '{}' ({}), kitchen {:08X} (player home {})", Name(a), c->GetFullName(), slot, r.homeBed,
				bed ? bed->GetBaseObject()->GetName() : "", bm && bm->GetModel() ? bm->GetModel() : "", r.homeKitchen, IsPlayerHome(c));
			return 1;
		}
		if (what == "home_bed" || what == "home_kitchen") {
			auto c = p ? p->GetParentCell() : nullptr;
			if (r.homeSetup != 1 || !c || c->GetFormID() != r.homeCell) return -1;
			const bool bedKind = what == "home_bed";
			auto spot = FindHomeSpot(c, bedKind ? "bed" : "kitchen", p->GetPosition());
			if (spot && spot->GetPosition().GetDistance(p->GetPosition()) > 600.0f) spot = nullptr;
			if (bedKind && spot && r.friendMode) {
				// a friend's bed is {his} own: not the one you share with a partner who lives here
				for (auto& [oid, o] : AllRels())
					if (oid != a->GetFormID() && o->lifeState >= 2 && !o->friendMode && o->homeBed == spot->GetFormID()) {
						Quote(a, "That's your bed - yours and your partner's. I need one of my own.", 6);
						return 0;
					}
				r.homeBed = spot->GetFormID();
				Quote(a, "My own bed. Perfect - I'll take it.", 6);
				spdlog::info("life: {} (friend) bed -> {:08X}", Name(a), r.homeBed);
				return 1;
			}
			if (bedKind && !spot && r.friendMode) { Quote(a, "There's no bed here. Show me a real one.", 6); return 0; }
			if (spot) (bedKind ? r.homeBed : r.homeKitchen) = spot->GetFormID();   // nothing near you: she keeps the one she found herself
			Quote(a, bedKind ? (spot ? "Our bed… I like it." : "Here? Alright - I'll find a place to sleep here.") : (spot ? "A proper hearth. I'll cook for us." : "I'll make this my kitchen then."), 1);
			spdlog::info("life: {} {} -> {:08X}", Name(a), what, spot ? spot->GetFormID() : 0);
			return 1;
		}
		if (what == "home_done") {
			if (r.homeSetup != 1) return -1;
			if (r.friendMode && !r.homeBed) { Quote(a, "Not yet - I still need a bed of my own. Show me one.", 6); return 0; }
			r.homeSetup = 0;
			r.lifeState = 3;
			r.lastHomeGreet = Now();
			Quote(a, r.friendMode ? "Then I live here now. Best housemates in Skyrim." : "Then this is where I live now. With you.", r.friendMode ? 6 : 1);
			Face(a, "happy", 6);
			r.aff = Clamp(r.aff + 3.0f, 0.0f, 100.0f);
			spdlog::info("life: {} lives with you now (slot {}, bed {:08X}, kitchen {:08X}, keeps job {})", Name(a), r.resSlot, r.homeBed, r.homeKitchen, r.keepsJob);
			return 1;
		}
		if (what.starts_with("work:")) {
			if (r.lifeState != 3) return -1;
			const auto h = static_cast<std::uint32_t>(std::stoul(what.substr(5)));
			auto w = FindWorkplace(h);
			if (!w) return -1;
			r.workplace = h;
			r.keepsJob = 0;
			Quote(a, Tf("Work at {0}? Yes - I'd like that. From {1} to {2}, then I'm home.", { w->name, std::to_string(static_cast<int>(w->from)), std::to_string(static_cast<int>(w->to)) }), 1);
			spdlog::info("life: {} works at '{}' now", Name(a), w->name);
			return 1;
		}
		if (what == "quitwork") {
			if (!r.workplace) return -1;
			r.workplace = 0;
			Quote(a, "No more shop work then. I'll be home.", 1);
			return 1;
		}
		if (what == "job") {
			if (r.lifeState != 3) return -1;
			r.keepsJob = r.keepsJob ? 0 : 1;
			Quote(a, r.keepsJob ? "Back to work by day, then. I'll be home in the evening." : "No more work? I'll be here at home for you.", 1);
			return 1;
		}
		if (what == "moveout") {
			if (r.lifeState < 2) return -1;
			if (r.stage >= kPartner && r.aff >= 50.0f) LegendeAct("heart_broken", 0.5f, a);   // (1.1) you sent your love out of your house
			r.lifeState = 0; r.homeSetup = 0; r.resSlot = -1; r.homeCell = 0;
			Quote(a, "I'll go back to my old place then. If that's what you want.", 2);
			r.aff = Clamp(r.aff - 6.0f, 0.0f, 100.0f);
			return 1;
		}
		return -1;
	}

	bool AtWork(RE::Actor* a)
	{
		Rel* r = a ? FindRel(a->GetFormID()) : nullptr;
		if (!r || r->lifeState != 3 || !r->workplace) return false;
		auto w = FindWorkplace(r->workplace);
		return w && WorkHours(*w, Hour());
	}

	// you come home: whoever lives with you comes to greet you (once per homecoming); you visit her at work: she is glad.
	// and the work clock: at the start and end of her hours the shop's package goes on / off
	void LifeTick(RE::Actor* player)
	{
		static double lastDrink = 0;
		if (const double rt = static_cast<double>(GetTickCount64()) / 1000.0; rt - lastDrink > 10.0) { lastDrink = rt; DrinkTick(); }
		static std::unordered_map<RE::FormID, bool> working;
		for (auto& [id, r] : AllRels()) {
			if (r->lifeState != 3 || !r->workplace) { if (working.erase(id)) if (auto a = RE::TESForm::LookupByID<RE::Actor>(id)) SendEvent("HB_Initiative", "work_off", 0.0f, a); continue; }
			auto a = RE::TESForm::LookupByID<RE::Actor>(id);
			if (!a) continue;
			const bool now = AtWork(a);
			auto it = working.find(id);
			if (it == working.end() || it->second != now) {
				working[id] = now;
				spdlog::info("life: {} {} work", Name(a), now ? "goes to" : "comes home from");
				SendEvent("HB_Initiative", now ? "work_on" : "work_off", 0.0f, a);
			}
		}
		// safety net: every 20 s (and right after loading) Papyrus checks that her aliases, factions, markers and work package
		// are what they should be and re-evaluates her AI - whatever interrupted it (a talk at shift change, a scene, a load)
		// emergency brake: nobody stays held in front of you forever (a lost answer, a script that died)
		if (const auto hid = g_holdId.load(); hid && !UI::inScene && !UI::PromptOpen() &&
		    std::chrono::steady_clock::now() - g_holdSince > std::chrono::seconds(90)) {
			g_holdId = 0;
			if (auto h = RE::TESForm::LookupByID<RE::Actor>(hid)) { spdlog::info("hold watchdog: letting {} go", Name(h)); SendEvent("HB_Initiative", "hold_release", 0.0f, h); }
		}
		// the conversation lock must never outlive the conversation: nobody holds her, no question, no dialogue, no scene -> free her
		{
			static std::chrono::steady_clock::time_point idleSince{};
			const auto lid = g_lockedId.load();
			const bool needed = !lid || lid == g_holdId.load() || UI::PromptOpen() || UI::TalkingTo(lid) || UI::inScene;
			if (needed) idleSince = {};
			else if (idleSince == std::chrono::steady_clock::time_point{}) idleSince = std::chrono::steady_clock::now();
			else if (std::chrono::steady_clock::now() - idleSince > std::chrono::seconds(4)) {
				idleSince = {};
				g_lockedId = 0;
				if (auto h = RE::TESForm::LookupByID<RE::Actor>(lid)) { spdlog::info("lock watchdog: {} was still locked after the talk - freed", Name(h)); SendEvent("HB_Initiative", "lock_clear", 0.0f, h); }
			}
		}
		// home routine: her way to bed or hearth is blocked (an odd navmesh in a house mod, furniture in the way) - she gets there anyway,
		// like Skyrim does with people it can't walk: as soon as you don't see her, at the latest after a minute
		{
			static std::unordered_map<RE::FormID, std::chrono::steady_clock::time_point> blockedSince;
			static auto lastCheck = std::chrono::steady_clock::now();
			const auto t = std::chrono::steady_clock::now();
			if (t - lastCheck > std::chrono::seconds(2)) {
				lastCheck = t;
				auto dh = RE::TESDataHandler::GetSingleton();
				static std::unordered_map<RE::FormID, float> blockedDist;
				static std::unordered_map<RE::FormID, int> blockedWhich;
				for (auto& [id, r] : AllRels()) {
					auto a = r->lifeState == 3 && r->resSlot >= 0 && !r->outWithYou ? RE::TESForm::LookupByID<RE::Actor>(id) : nullptr;
					auto pk = a && !UI::inScene && a->Is3DLoaded() && !a->IsDead() && !a->IsInCombat() && !a->GetCurrentScene() && id != g_holdId.load() ? a->GetCurrentPackage() : nullptr;   // (1.2) a quest scene has her: hands off
					// trace (to find WHY Skyrim gives her its way-blocked package): every change of her package or of her "movement blocked" flag
					{
						static std::unordered_map<RE::FormID, std::uint64_t> lastSeen;
						const auto pkId = pk ? pk->GetFormID() : 0u;
						const bool mb = a && a->GetActorRuntimeData().boolFlags.all(RE::Actor::BOOL_FLAGS::kMovementBlocked);
						const std::uint64_t key = (static_cast<std::uint64_t>(pkId) << 1) | (mb ? 1u : 0u);
						if (a && lastSeen[id] != key) {
							auto pl = RE::PlayerCharacter::GetSingleton();
							spdlog::info("trace: {} package {:08X} type {} movementBlocked {} | dontMove(hold) {} | player {:.0f} away | lock {} | prompt {} | hour {:.2f}", Name(a), pkId,
								pk ? static_cast<int>(pk->packData.packType.get()) : -1, mb, id == g_holdId.load(), pl ? pl->GetPosition().GetDistance(a->GetPosition()) : -1.0f,
								g_lockedId == id, UI::PromptOpen(), Hour());
							lastSeen[id] = key;
						}
					}
					int which = 0;   // where her home routine wants her now: 1 bed, 2 kitchen
					for (int k = 0; pk && k < 3 && !which; ++k)
						if (auto hp = dh->LookupForm<RE::TESPackage>(0x930 + r->resSlot * 4 + k, "Herzensband.esp"); hp && hp->packConditions.IsTrue(a, a))
							which = k == 0 ? 1 : 2;
					auto m = which ? dh->LookupForm<RE::TESObjectREFR>(0x910 + r->resSlot * 4 + which, "Herzensband.esp") : nullptr;
					const float dist = m ? m->GetPosition().GetDistance(a->GetPosition()) : 0.0f;
					// at her bed at bedtime but still standing (the bed belongs to you, a mod bed the sleep package won't take): she lies down herself
					static std::unordered_map<RE::FormID, std::chrono::steady_clock::time_point> besideBed;
					if (m && which == 1 && dist < 350.0f && m->GetParentCell() == a->GetParentCell() && a->AsActorState() &&
					    a->AsActorState()->GetSitSleepState() == RE::SIT_SLEEP_STATE::kNormal) {
						auto [bt, fresh] = besideBed.try_emplace(id, t);
						if (!fresh && t - bt->second > std::chrono::seconds(20)) {
							besideBed.erase(bt);
							spdlog::info("life: {} - at the bed for 20 s but not in it - lies down", Name(a));
							SendEvent("HB_Initiative", "home_bed_in", 1.0f, a);
						}
					} else besideBed.erase(id);
					// Skyrim's own "way blocked" package (someone stood in her way once) - Skyrim leaves her standing in it for an hour;
					// a fresh start of her AI (in place, no step toward anyone) lets her walk her routine again
					static std::unordered_map<RE::FormID, std::chrono::steady_clock::time_point> wayBlocked;
					if (pk && pk->packData.packType.get() == RE::PACKAGE_TYPE::kMovementBlocked) {
						auto [wb, fresh] = wayBlocked.try_emplace(id, t);
						if (!fresh && t - wb->second > std::chrono::seconds(3)) {   // idle markers off the navmesh (Breezehome cupboard, hearth) leave her ~30 units beside it
							wb->second = t;
							// the cause: she stands where no navmesh is (pushed off by a teleport - ours or a follower catch-up - or a house
							// mod's gap): Skyrim can't find a single path, so it blocks her. Back onto the nearest navmesh, then her package.
							const auto before = a->GetPosition();
							const bool snapped = a->MoveToNearestNavmesh(0.0f);
							spdlog::info("life: {} - Skyrim's way-blocked package for 3 s - onto the nearest navmesh {} (moved {:.0f})", Name(a), snapped, before.GetDistance(a->GetPosition()));
							// a second block in a row: the navmesh was not the reason (she stood at a piece of furniture whose way out
							// Skyrim can't find) - Papyrus walks her out with a real path order, the way our "come to you" walk always gets her loose
							static std::unordered_map<RE::FormID, std::pair<int, std::chrono::steady_clock::time_point>> streak;
							auto& st = streak[id];
							st.first = (t - st.second < std::chrono::seconds(40)) ? st.first + 1 : 1;
							st.second = t;
							SendEvent("HB_Initiative", "home_unblock", static_cast<float>(st.first), a);
						}
					} else wayBlocked.erase(id);
					// upstairs in a house mod without navmesh she can't take a single step: Skyrim gives her its "way blocked" package and she
					// stands there all night. Away from her bed and awake = stuck, whatever the radius of her sleep package says.
					const bool sleeping = m && a->AsActorState() && a->AsActorState()->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal;
					if (!m || m->GetParentCell() != a->GetParentCell() || (which == 1 ? (sleeping || dist < 350.0f) : dist < 420.0f)) { blockedSince.erase(id); continue; }   // asleep (in any bed) or at the hearth: where she should be
					// stuck = no real step closer for a while (a cat in the way, a narrow house, an odd navmesh) - whatever package type that shows
					auto it = blockedSince.find(id);
					const int key = which * 100000 + static_cast<int>(m->GetFormID() & 0xFFFF);
					if (it == blockedSince.end() || blockedDist[id] - dist > 60.0f || blockedWhich[id] != key) {
						if (it != blockedSince.end() && blockedWhich[id] == key) { it->second = t; blockedDist[id] = dist; continue; }   // progress
						blockedSince[id] = t; blockedDist[id] = dist; blockedWhich[id] = key;
						continue;
					}
					bool los = false;
					const bool seen = player && player->GetParentCell() == a->GetParentCell() && player->HasLineOfSight(a, los);
					if (seen) { it->second = t; continue; }   // like Skyrim: nobody is moved while you watch
					if (t - it->second > std::chrono::seconds(15)) {
						blockedSince.erase(it);
						spdlog::info("life: {} - no closer to the {} for {} s ({:.0f} away, package type {}) - moved there ({})", Name(a), which == 1 ? "bed" : "kitchen",
							15, dist, static_cast<int>(pk->packData.packType.get()), "out of your sight");
						SendEvent("HB_Initiative", "home_unstick", static_cast<float>(which), a);
					}
				}
			}
		}
		static auto lastSync = std::chrono::steady_clock::now() - std::chrono::seconds(60);
		const auto nowR = std::chrono::steady_clock::now();
		if (g_lifeResync || nowR - lastSync > std::chrono::seconds(20)) {
			lastSync = nowR;
			const bool all = g_lifeResync.exchange(false);
			for (auto& [id, r] : AllRels()) {
				if (r->lifeState == 0 && r->resSlot < 0) continue;
				auto a = RE::TESForm::LookupByID<RE::Actor>(id);
				if (a && (all || a->Is3DLoaded())) SendEvent("HB_Initiative", "life_sync", 0.0f, a);
			}
		}
		// she follows you: through a door she walks along; after a teleport or fast travel she simply arrives with you
		static auto cellChanged = nowR;
		static bool catchUpDone = true;
		static RE::FormID lastCell = 0;
		auto c = player ? player->GetParentCell() : nullptr;
		const RE::FormID cid = c ? c->GetFormID() : 0;
		if (!catchUpDone && nowR - cellChanged > std::chrono::seconds(3)) {
			catchUpDone = true;
			for (auto& [id, r] : AllRels()) {
				if (r->lifeState != 1 && !(r->lifeState == 2 && r->homeSetup == 0) && r->homeSetup != 1 && !r->outWithYou) continue;
				auto a = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!a || a->IsDead() || a->IsInCombat()) continue;
				const bool lost = a->GetParentCell() != c || a->GetPosition().GetDistance(player->GetPosition()) > 2500.0f;
				if (lost) { spdlog::info("life: {} catches up with you", Name(a)); SendEvent("HB_Initiative", "catch_up", 0.0f, a); }
			}
		}
		if (cid == lastCell) return;
		lastCell = cid;
		cellChanged = nowR;
		catchUpDone = false;
		if (!cid) return;
		for (auto& [id, r] : AllRels()) {
			if (r->lifeState != 3) continue;
			auto a = RE::TESForm::LookupByID<RE::Actor>(id);
			if (Now() - r->lastHomeGreet < 0.25) continue;   // not every time you step out for a moment
			if (r->homeCell == cid) {
				r->greetPending = 1 + static_cast<std::int32_t>(std::min(1000.0, (Now() - r->lastSeen) * 10.0));
				spdlog::info("life: you came home - {:08X} will greet you", id);
			} else if (a && AtWork(a) && a->GetParentCell() == c) {
				r->greetPending = -1;   // you came to see her at work
				spdlog::info("life: you visit {} at work", Name(a));
			}
		}
	}

	bool HomeNews(RE::Actor* a, Rel& r)
	{
		if (!r.greetPending) return false;
		const std::int32_t gp = r.greetPending;
		r.greetPending = 0;
		r.lastHomeGreet = Now();
		if (gp > 0) StressAdd(-6.0f, Fill("{n} welcomes you home", a).c_str());
		const auto t = GetTraits(a);
		if (r.friendMode) {   // (1.1) a friend who lives with you: glad, not lovesick
			static const std::vector<const char*> fv = { "Come to check on me at work? Good to see you.", "Ha! Spying on me? Grab a seat, I'm nearly done." };
			static const std::vector<const char*> fb = { "Hey, you're back! The house is still standing.", "There you are. I saved you some stew.", "Back at last! You've got stories to tell, I can see it." };
			const auto& pool = gp < 0 ? fv : fb;
			Quote(a, pool[static_cast<std::size_t>(Rand01() * pool.size()) % pool.size()], 6);
			Face(a, "smile", 5);
			spdlog::info("{} (friend) greets you {}", Name(a), gp < 0 ? "at work" : "at home");
			return true;
		}
		if (gp < 0) {
			static const std::vector<const char*> visit = { "Love! You came to see me at work? That's so sweet.", "There you are - come to keep me company? Just don't scare off the customers.", "What a nice surprise. I'll be home at closing time, promise." };
			Quote(a, visit[static_cast<std::size_t>(Rand01() * visit.size()) % visit.size()], 1);
			Face(a, "happy", 6);
			spdlog::info("{} is glad you visit her at work", Name(a));
			return true;
		}
		const double away = (gp - 1) / 10.0;
		static const std::vector<const char*> back = { "There you are! Welcome home, love.", "You're home! I missed you.", "Finally. Come here, you." };
		static const std::vector<const char*> long_ = { "You were gone so long… I kept the fire going every night.", "Days and days! Don't do that to me again. …Welcome home." };
		const auto& pool = away > 3.0 ? long_ : back;
		Quote(a, pool[static_cast<std::size_t>(Rand01() * pool.size()) % pool.size()], 1);
		Face(a, t.pers == kShy ? "blush" : "happy", 6);
		spdlog::info("{} welcomes you home (away {:.1f} days)", Name(a), away);
		return true;
	}
}
