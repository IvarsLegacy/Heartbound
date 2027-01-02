// Herzensband - SKSE entry, Papyrus natives (script HB_Core), co-save, events, input
#include "HB.h"
#include <filesystem>
#include <fstream>
#include <thread>

#include <spdlog/sinks/basic_file_sink.h>

namespace HB
{
	void SendEvent(const char* name, const std::string& str, float num, RE::TESForm* sender)
	{
		auto src = SKSE::GetModCallbackEventSource();
		if (!src) return;
		// (1.1) prepared for removal: nothing goes out any more - not to our scripts, not to Legende or other mods
		// (only the menu's own "switch back on" still reaches the script)
		if (HBOff() && std::string_view(name) != "HB_Action") return;
		const std::string n = name, s = n == "HB_Notify" ? Tr(str) : str;   // (1.2) notes on screen in the player's language
		auto send = [n, s, num, sender, src] {
			SKSE::ModCallbackEvent ev{ n.c_str(), s.c_str(), num, sender };
			src->SendEvent(&ev);
		};
		if (auto t = SKSE::GetTaskInterface()) t->AddTask(send);
		else send();
	}

	void Face(RE::Actor* a, const char* mood, float seconds)
	{
		if (a && Cfg("emotes")) UI::Emote(a, mood);
		if (!a || !Cfg("expressions")) return;
		SendEvent("HB_Face", mood, seconds, a);
	}
}

namespace
{
	using namespace HB;
	using SFT = RE::StaticFunctionTag;

	bool IsReady(SFT*) { return true; }
	std::int32_t GetVersion(SFT*) { return kVersion; }
	// BSFixedString is case-insensitively pooled: "kiss" can come back as "Kiss"
	std::string Low(const RE::BSFixedString& f)
	{
		std::string s = f.c_str() ? f.c_str() : "";
		std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return s;
	}
	std::int32_t PAttempt(SFT*, RE::Actor* a, RE::BSFixedString act) { return Attempt(a, Low(act).c_str()); }
	void PSceneEnded(SFT*, RE::Actor* a, RE::BSFixedString kind) { SceneEnded(a, Low(kind).c_str()); }
	std::int32_t PReportIntimacy(SFT*, RE::Actor* a, std::int32_t level) { return ReportIntimacy(a, level); }
	void PFirstTime(SFT*, RE::Actor* a, std::int32_t bits, bool speakNow) { FirstTime(a, bits, speakNow); }
	void PFertility(SFT*, RE::Actor* mother, RE::Actor* father, std::int32_t kind) { FertilityEvent(mother, father, kind); }   // (1.2.5)
	void PAddJealousy(SFT*, RE::Actor* a, float amount) { AddJealousy(a, amount); }
	void PGiftItem(SFT*, RE::Actor* a, RE::TESForm* f, std::int32_t n) { GiftItem(a, f, n); }
	void PGiftDone(SFT*, RE::Actor* a) { GiftDone(a); }
	bool PAsk(SFT*, RE::Actor* a, RE::BSFixedString act) { return a && UI::Ask(a, Low(act).c_str()); }
	void PSetBusy(SFT*, bool b) { AI::SetBusy(b); }
	void PToast(SFT*, RE::BSFixedString t, std::int32_t kind) { Toast(t.c_str(), kind); }
	void PQuote(SFT*, RE::Actor* a, RE::BSFixedString t, std::int32_t kind) { if (a) Quote(a, t.c_str(), kind); }
	std::int32_t PGetStage(SFT*, RE::Actor* a)
	{
		if (!a) return 0;
		std::scoped_lock l(Lock());
		auto r = FindRel(a->GetFormID());
		return r ? r->stage : 0;
	}
	// (1.2.7) for the OStim NPCs patch: a partner who does not share you is never picked for scenes with others
	bool PKeepsFaithful(SFT*, RE::Actor* a)
	{
		if (!a || HBOff()) return false;
		std::scoped_lock l(Lock());
		auto r = FindRel(a->GetFormID());
		return r && r->stage >= kPartner && !AcceptsOthers(a, *r);
	}
	float PGetStat(SFT*, RE::Actor* a, RE::BSFixedString key)
	{
		if (!a) return 0;
		std::scoped_lock l(Lock());
		const std::string k = Low(key);
		if (k == "attraction") return Attraction(a);
		if (k == "charm") return Charm();
		if (k == "leads") return static_cast<float>(LeadsScene(a));   // (1.1) 1 they lead, 0 you, -1 OStim decides
		if (k == "autolead") {   // (1.5) rolled once per scene: 1 the partner drives it (OStim auto mode)
			std::string why;
			const bool on = AutoLeads(a, &why);
			spdlog::info("scene lead: {} {} ({})", Name(a), on ? "takes over - OStim auto mode" : "leaves it to you", why);
			return on ? 1.0f : 0.0f;
		}
		// (1.2.5) the character, also for someone Heartbound has not met yet
		if (k == "libido") return static_cast<float>(GetTraits(a).libido);
		if (k == "pers") return static_cast<float>(GetTraits(a).pers);
		if (k == "arousal") return OslArousal(a);   // (1.2.8) OSL / SLO Aroused, -1 without them
		auto r = FindRel(a->GetFormID());
		if (!r) return 0;
		if (k == "aff") return r->aff;
		if (k == "trust") return r->trust;
		if (k == "desire") return r->desire;
		if (k == "jeal") return r->jeal;
		if (k == "affair") return r->affair ? 1.0f : 0.0f;
		if (k == "stage") return static_cast<float>(r->stage);
		if (k == "friend") return static_cast<float>(r->friendMode);   // (1.1) friendship
		if (k == "flevel") return static_cast<float>(r->fLevel);
		if (k == "bond") return r->fBond;
		if (k == "fwb") return static_cast<float>(r->fwb);
		if (k == "fmore") return static_cast<float>(r->fMore);
		return 0;
	}
	std::int32_t PGetSetting(SFT*, RE::BSFixedString key) { return Cfg(Low(key).c_str()); }
	void PSetSetting(SFT*, RE::BSFixedString key, std::int32_t v)
	{
		// keys come lower-cased from Papyrus: find the real one
		std::string k = Low(key);
		for (auto& d : SettingDefs()) if (_stricmp(d.key, k.c_str()) == 0) k = d.key;
		SetCfg(k, v);
		spdlog::info("setting {} = {} (MCM)", k, v);
	}
	void PSetOff(SFT*, bool off) { HBSetOff(off); }
	bool PIsOff(SFT*) { return HBOff(); }
	RE::BSFixedString PTr(SFT*, RE::BSFixedString s) { return Tr(s.c_str()).c_str(); }   // (1.2) script texts translated
	std::vector<RE::Actor*> PKnownActors(SFT*) { return KnownActors(); }
	std::vector<RE::Actor*> PGetBedPartners(SFT*)
	{
		std::scoped_lock l(Lock());
		return AI::BedPartners();
	}
	void PImportORomance(SFT*, RE::Actor* a, float love, std::int32_t part, float like, float hate) { ImportORomance(a, love, part, like, hate); }
	bool PNeedsImport(SFT*) { return !g_imported; }
	void PMarkImported(SFT*) { g_imported = true; }
	RE::TESObjectREFR* PDateSpot(SFT*, RE::Actor* a) { return a ? DateSpotFor(a) : nullptr; }
	RE::BSFixedString PDateSpotName(SFT*, RE::TESObjectREFR* s) { return DateSpotName(s).c_str(); }
	void PSetMeetingSpot(SFT*, RE::Actor* a, RE::TESObjectREFR* spot, RE::BSFixedString place, std::int32_t type) { SetMeetingSpot(a, spot, place.c_str(), type); }
	void PMeetingDone(SFT*, RE::Actor* a, std::int32_t result) { MeetingDone(a, result); }
	RE::Actor* PGetMeetingActor(SFT*)
	{
		std::scoped_lock l(Lock());
		return g_rdv.actor ? RE::TESForm::LookupByID<RE::Actor>(g_rdv.actor) : nullptr;
	}
	RE::TESObjectREFR* PGetMeetingSpot(SFT*)
	{
		std::scoped_lock l(Lock());
		return g_rdv.spot ? RE::TESForm::LookupByID<RE::TESObjectREFR>(g_rdv.spot) : nullptr;
	}
	std::int32_t PGetMeetingState(SFT*)
	{
		// 0 none, 1 arranged (waiting for time), 2 NPC on the way / waiting, 3 met
		std::scoped_lock l(Lock());
		if (!g_rdv.active) return 0;
		if (g_rdv.met) return 3;
		return g_rdv.prepared ? 2 : 1;
	}
	std::int32_t PGetMeetingType(SFT*) { return g_rdv.type; }
	float PGetMeetingHoursLeft(SFT*)
	{
		std::scoped_lock l(Lock());
		return g_rdv.active ? static_cast<float>((g_rdv.start - Now()) * 24.0) : -99.0f;
	}
	std::int32_t PGesture(SFT*, RE::BSFixedString kind) { return Gesture(Low(kind).c_str()); }
	void PSetInScene(SFT*, bool b)
	{
		UI::inScene = b;
		UI::SceneControls(b);   // (1.2.6) before the close below gives them back
		if (b) UI::CloseForInterruption("a scene started");   // (1.2.2)
	}
	float PAttraction(SFT*, RE::Actor* a) { return a ? Attraction(a) : 0.0f; }
	bool PInterested(SFT*, RE::Actor* a) { return a && InterestAllowed(a); }
	void POpenMenu(SFT*) { UI::OpenMain(); }
	void PSelfTest(SFT*, std::int32_t scene) { StartSelfTest(scene); }
	// (1.2) test: every menu page built in the loaded language - texts that still show in English go to the log
	void PDebugQuiet(SFT*, RE::Actor* a) { spdlog::info("quiet check: {}", AI::QuietReport(a)); }
	void PDebugLangScan(SFT*, RE::Actor* a)
	{
		const RE::FormID who = a ? a->GetFormID() : 0;
		SKSE::GetTaskInterface()->AddTask([who] {
			std::vector<std::string> pages = { "main", "people", "gestures", "settings", "help", "outfit", "scenes" };
			for (auto& d : SettingDefs())
				if (std::string c = std::string("cat:") + d.cat; std::string_view(d.cat) != "MCM" && std::ranges::find(pages, c) == pages.end()) pages.push_back(c);
			std::set<std::string> seen;
			auto scan = [&](const std::string& pg, RE::FormID id) {
				for (auto& l : LangLeftovers(UI::DebugPage(pg, id)))
					if (seen.insert(l).second) spdlog::info("lang leftover [{}] {}", pg, l);
			};
			for (auto& pg : pages) scan(pg, 0);
			if (who)
				for (auto pg : { "person", "talk", "talk:aff", "talk:out", "talk:future" }) scan(pg, who);
			spdlog::info("lang scan ({}, {} translated texts): {} leftovers", LangName(), LangActive() ? "some" : "no", seen.size());
		});
	}
	// test helpers (console / DevBench only)
	void PDebugSet(SFT*, RE::Actor* a, float aff, float desire, std::int32_t stage)
	{
		if (!a) return;
		std::scoped_lock l(Lock());
		Rel& r = GetRel(a);
		r.aff = aff; r.desire = desire; r.trust = std::max(r.trust, 50.0f);
		if (stage >= 0) r.stage = stage;
		r.secret = false; r.heartbroken = false; r.blockedUntil = -99.0; r.lastInit = -99.0; r.lastRejected = -99.0;
		spdlog::info("TEST debug set {} aff {} desire {} stage {}", Name(a), aff, desire, r.stage);
	}
	void PDebugFriend(SFT*, RE::Actor* a, float bond)
	{
		if (!a) return;
		std::scoped_lock l(Lock());
		Rel& r = GetRel(a);
		r.fBond = bond;
		if (r.friendMode && r.fLevel < 3) r.fLevel = bond >= 70.0f ? 2 : bond >= 40.0f ? 1 : 0;
		r.fLastAsk = -99.0; r.fLastMore = -99.0; r.fStrainUntil = -99.0; r.fLastAdvice = -99.0; r.lastInit = -99.0;
		spdlog::info("TEST debug friend {} bond {} level {} mode {}", Name(a), bond, r.fLevel, r.friendMode);
	}
	void PDebugInitiative(SFT*, RE::Actor* a, RE::BSFixedString act)
	{
		if (!a) return;
		AI::SetBusy(true);
		spdlog::info("TEST debug initiative {} {}", Name(a), act.c_str());
		SendEvent("HB_Initiative", Low(act).c_str(), 0, a);
	}
	// (1.2.7) SkyrimNet (HB_SkyrimNet.psc): its decorator and the actions its AI may choose
	RE::Actor* PGetConsort(SFT*) { const auto id = ConsortId(); return id ? RE::TESForm::LookupByID<RE::Actor>(id) : nullptr; }
	void PRealmDeed(SFT*, RE::BSFixedString deed) { RealmDeed(Low(deed)); }
	RE::BSFixedString PSkyrimNetJson(SFT*, RE::Actor* a) { return SkyrimNetJson(a).c_str(); }
	bool PSkyrimNetCan(SFT*, RE::Actor* a, RE::BSFixedString act) { return AI::SkyrimNetAction(a, Low(act), false); }
	bool PSkyrimNetDo(SFT*, RE::Actor* a, RE::BSFixedString act) { return AI::SkyrimNetAction(a, Low(act), true); }
	// (1.4) Nexus: falling asleep together only moved the clock - no level up, no Rested, Survival Mode and Sunhelm counted
	// the hours as awake (hungry, thirsty and tired afterwards). Now it is Skyrim's own sleep: its sleep menu, as if you had
	// lain down in a bed (no owner check - {his} bed or an inn bed {he} rented). Skyrim refuses in combat, with enemies near.
	bool POpenSleepMenu(SFT*)
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		if (!p || !p->CanSleepWait(nullptr)) { spdlog::info("sleep together: Skyrim does not let you rest now"); return false; }
		SKSE::GetTaskInterface()->AddUITask([] { RE::SleepWaitMenu::ToggleOpenMenu(true); });
		spdlog::info("sleep together: Skyrim's sleep menu opened");
		return true;
	}
	void POpenPerson(SFT*, RE::Actor* a) { if (a) UI::OpenPerson(a); }
	void POpenTalk(SFT*, RE::Actor* a) { if (a) UI::OpenTalk(a); }
	void PHoldStarted(SFT*, RE::Actor* a) { if (a) { g_holdId = a->GetFormID(); g_holdSince = std::chrono::steady_clock::now(); } }
	// Skyrim's own conversation state, as its dialogue does it: the engine stops her, turns her to you and
	// points her head (and eyes) at you. Released again when Heartbound is done with her.
	void PDialogueLock(SFT*, RE::Actor* a, bool on)
	{
		if (!a || a->IsPlayerRef()) return;
		const RE::FormID id = a->GetFormID();
		SKSE::GetTaskInterface()->AddTask([id, on] {
			auto x = RE::TESForm::LookupByID<RE::Actor>(id);
			if (!x) return;
			// no SetDialogueWithPlayer here: the engine answers it with Skyrim's own dialogue menu on top of ours.
			// Standing still is our still package + SetDontMove; turning to you and the eyes on you follow below.
			if (on) {
				x->StopMoving(1.0f);
				g_lockedId = id;
				// she turns to you, as in Skyrim's dialogue - unless she sits
				const bool seated = x->AsActorState() && x->AsActorState()->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal;
				if (auto pl = RE::PlayerCharacter::GetSingleton(); pl && !seated) {
					const auto d = pl->GetPosition() - x->GetPosition();
					x->SetHeading(std::atan2(d.x, d.y));
				}
			} else if (g_lockedId == id) g_lockedId = 0;
			if (auto proc = x->GetActorRuntimeData().currentProcess; proc && proc->high)
				proc->high->SetHeadtrackTarget(RE::HighProcessData::HEAD_TRACK_TYPE::kDialogue, on ? RE::PlayerCharacter::GetSingleton() : nullptr);
			spdlog::info("dialogue lock {} {}", Name(x), on ? "on" : "off");
		});
	}
	// test: the outside door that leads into the cell with this name (Breezehome) - the player walks in through it like anyone
	RE::TESObjectREFR* PTestDoorInto(SFT*, RE::BSFixedString name)
	{
		const std::string want = Low(name);
		RE::TESObjectREFR* found = nullptr;
		const auto& [map, lock] = RE::TESForm::GetAllForms();
		RE::BSReadLockGuard g{ lock };
		if (!map) return nullptr;
		for (auto& [id, f] : *map) {
			auto r = f ? f->As<RE::TESObjectREFR>() : nullptr;
			if (!r || !r->GetBaseObject() || !r->GetBaseObject()->Is(RE::FormType::Door)) continue;
			auto tp = r->extraList.GetByType<RE::ExtraTeleport>();
			if (!tp || !tp->teleportData) continue;
			auto to = tp->teleportData->linkedDoor.get();
			auto toCell = to ? to->GetParentCell() : nullptr;
			auto myCell = r->GetParentCell();
			if (!toCell || !toCell->GetFullName() || Low(toCell->GetFullName()).find(want) == std::string::npos) continue;
			if (myCell && myCell->GetFullName() && Low(myCell->GetFullName()).find(want) != std::string::npos) continue;   // the door out, not in
			const bool exact = Low(toCell->GetFullName()) == want;
			if (found && !exact) continue;   // "Rosewood Estate" is the house, not "Rosewood Estate Guard Tower"
			found = r;
			spdlog::info("TEST door into '{}': {:08X} in '{}'", toCell->GetFullName(), r->GetFormID(), myCell && myCell->GetFullName() ? myCell->GetFullName() : "?");
			if (exact) break;
		}
		return found;
	}
	bool PTalkingTo(SFT*, RE::Actor* a) { return a && UI::TalkingTo(a->GetFormID()); }
	void PHoldEnded(SFT*, RE::Actor* a) { if (!a || a->GetFormID() == g_holdId) g_holdId = 0; }
	void PDebugPad(SFT*, RE::BSFixedString k) { std::string s = Low(k); SKSE::GetTaskInterface()->AddTask([s] { UI::PadInput(s.c_str()); }); }
	bool PIsPromptOpen(SFT*) { return UI::PromptOpen(); }
	void PDebugAction(SFT*, RE::Actor* a, RE::BSFixedString act) { const std::string s = Low(act); if (a || s.starts_with("gesture_")) SendEvent("HB_Action", s.c_str(), 0, a); }
	// test: show a symbol above someone (heart, hearts, broken, cloud, question, disgust, fear)
	void PDebugEmote(SFT*, RE::Actor* a, RE::BSFixedString sym) { if (a) UI::EmoteSym(a, Low(sym).c_str()); }
	void PCloseMenus(SFT*) { SKSE::GetTaskInterface()->AddTask([] { UI::CloseMenu(); }); }
	void PTalkNow(SFT*, RE::Actor* a)
	{
		if (!a) return;
		std::scoped_lock l(Lock());
		auto& r = GetRel(a);
		r.lastLife = -99;
		const bool said = BondMoment(a, r);
		spdlog::info("talk now {}: said something {}", Name(a), said);
	}
	std::vector<std::int32_t> PLifeInfo(SFT*, RE::Actor* a)
	{
		if (!a) return { 0, -1, 0, 0, 0, 0, 0 };
		std::scoped_lock l(Lock());
		auto& r = GetRel(a);
		return { r.lifeState, r.resSlot, static_cast<std::int32_t>(r.homeBed), static_cast<std::int32_t>(r.homeKitchen), r.keepsJob, r.homeSetup, r.outWithYou ? 1 : 0 };
	}
	// after any MoveTo of ours: onto the nearest navmesh, so she can walk again (off it Skyrim blocks her way)
	bool PSnapToNavmesh(SFT*, RE::Actor* a)
	{
		return a && a->MoveToNearestNavmesh(0.0f);
	}
	// the spray when throwing up: our spell, but its model and sound are Animated Inebriation's own loose files (installed
	// separately, plugin off). Only if both are really on disk - otherwise None and she just throws up without it.
	RE::SpellItem* PVomitSpray(SFT*, RE::Actor* a) { return VomitSprayFor(a); }
	// the bed (1) or hearth (2) she knows in her home - None if none found
	RE::TESObjectREFR* PLifeSpot(SFT*, RE::Actor* a, std::int32_t which)
	{
		Rel* r = a ? FindRel(a->GetFormID()) : nullptr;
		if (!r) return nullptr;
		const RE::FormID id = which == 1 ? r->homeBed : which == 2 ? r->homeKitchen : 0;
		return id ? RE::TESForm::LookupByID<RE::TESObjectREFR>(id) : nullptr;
	}
	// she can't get into her bed (a house mod's bed she can't reach): the next bed in the house becomes hers
	RE::TESObjectREFR* PLifeNextBed(SFT*, RE::Actor* a)
	{
		static std::unordered_map<RE::FormID, std::vector<RE::FormID>> tried;
		Rel* r = a ? FindRel(a->GetFormID()) : nullptr;
		auto old = r && r->homeBed ? RE::TESForm::LookupByID<RE::TESObjectREFR>(r->homeBed) : nullptr;
		auto c = old ? old->GetParentCell() : nullptr;
		if (!r || !c) return nullptr;
		auto& t = tried[a->GetFormID()];
		t.push_back(r->homeBed);
		auto next = FindHomeSpot(c, "bed", old->GetPosition(), &t);
		spdlog::info("life: {} can't get into bed {:08X} - next bed {:08X} (tried {})", Name(a), r->homeBed, next ? next->GetFormID() : 0, t.size());
		if (next) r->homeBed = next->GetFormID();
		else t.clear();   // none left: start over next night
		return next;
	}
	RE::TESPackage* PWorkPackage(SFT*, RE::Actor* a)
	{
		Rel* r = a ? FindRel(a->GetFormID()) : nullptr;
		auto w = r && r->workplace ? FindWorkplace(r->workplace) : nullptr;
		return w ? RE::TESForm::LookupByID<RE::TESPackage>(w->package) : nullptr;
	}
	RE::Actor* PWorkReplaces(SFT*, RE::Actor* a)
	{
		Rel* r = a ? FindRel(a->GetFormID()) : nullptr;
		auto w = r && r->workplace ? FindWorkplace(r->workplace) : nullptr;
		return w && w->replaces ? RE::TESForm::LookupByID<RE::Actor>(w->replaces) : nullptr;
	}
	bool PAtWork(SFT*, RE::Actor* a) { return AtWork(a); }
	void PRegisterWorkplace(SFT*, RE::BSFixedString name, RE::TESPackage* pkg, float from, float to, RE::Actor* replaces)
	{
		if (!pkg || name.empty()) return;
		Workplace w;
		w.name = name.c_str(); w.package = pkg->GetFormID(); w.from = from; w.to = to; w.replaces = replaces ? replaces->GetFormID() : 0;
		AddWorkplace(std::move(w));
	}
	void PMeetingNotYet(SFT*) { std::scoped_lock l(Lock()); g_rdv.met = false; spdlog::info("meeting: not yet - she could not reach you"); }
	void PDebugMenu(SFT*, RE::BSFixedString c) { UI::DebugCommand(c.c_str()); }
	RE::BSFixedString PUserScene(SFT*, RE::BSFixedString cat) { std::scoped_lock l(Lock()); return PickUserScene(Low(cat)).c_str(); }
	void PEndSceneCamera(SFT*) { SKSE::GetTaskInterface()->AddTask([] { UI::EndSceneCamera(); }); }
	void PDebugBond(SFT*, RE::Actor* a, RE::BSFixedString c)
	{
		const std::string s = Low(c);
		SKSE::GetTaskInterface()->AddTask([a, s] { std::scoped_lock l(Lock()); BondDebug(a, s); });
	}
	void PFrameScene(SFT*, RE::Actor* a) { SKSE::GetTaskInterface()->AddTask([a] { UI::FrameScene(a); }); }
	// (1.2.5) OSpotlight films OStim scenes itself (its own free-camera hooks and auto camera): then Heartbound leaves
	// the scene camera alone instead of switching the free camera on and placing it as well (reported crash)
	bool PSceneCameraByOther(SFT*)
	{
		const bool other = GetModuleHandleA("OSpotlight.dll") != nullptr;
		static bool logged = false;
		if (!logged) { logged = true; spdlog::info("scene camera: {}", other ? "OSpotlight installed - it films the scenes" : "Heartbound's own"); }
		return other;
	}
	void PTestReport(SFT*, RE::BSFixedString t) { spdlog::info("TEST papyrus {}", GameStr(t.c_str())); }
	void PSay(SFT*, RE::Actor* a, RE::BSFixedString key) { if (a) Say(a, Low(key).c_str()); }
	void PToastKey(SFT*, RE::Actor* a, RE::BSFixedString key);

	// ---- home of an NPC: the interior cell they were placed in by the game, and its load doors
	RE::TESObjectCELL* HomeCell(RE::Actor* a)
	{
		if (!a) return nullptr;
		RE::NiPoint3 pos, rot;
		RE::TESForm* wc = nullptr;
		if (!a->GetEditorLocation(pos, rot, wc, nullptr) || !wc) return nullptr;
		auto cell = wc->As<RE::TESObjectCELL>();
		if (!cell || !cell->IsInteriorCell()) return nullptr;
		return cell;
	}

	// interior door of the home (whose teleport target is outside) and that outside door
	std::pair<RE::TESObjectREFR*, RE::TESObjectREFR*> HomeDoors(RE::Actor* a)
	{
		std::pair<RE::TESObjectREFR*, RE::TESObjectREFR*> out{ nullptr, nullptr };
		auto cell = HomeCell(a);
		if (!cell) return out;
		cell->ForEachReference([&](RE::TESObjectREFR* r) {
			if (!r) return RE::BSContainer::ForEachResult::kContinue;
			auto tp = r->extraList.GetByType<RE::ExtraTeleport>();
			if (!tp || !tp->teleportData) return RE::BSContainer::ForEachResult::kContinue;
			auto other = tp->teleportData->linkedDoor.get();
			if (!other) return RE::BSContainer::ForEachResult::kContinue;
			auto oc = other->GetParentCell();
			if (oc && !oc->IsInteriorCell()) {
				out = { r, other.get() };
				return RE::BSContainer::ForEachResult::kStop;
			}
			if (!out.first) out = { r, other.get() };
			return RE::BSContainer::ForEachResult::kContinue;
		});
		return out;
	}

	RE::FormID g_publicCell = 0;
	bool g_wasPublic = false;

	RE::TESObjectREFR* PFindHomeDoor(SFT*, RE::Actor* a)
	{
		auto cell = HomeCell(a);
		if (!cell) return nullptr;
		// inns, shops with many residents, castles: not a private home - except for a lady who invites you to her chambers herself
		const auto* sp = FindSpecial(a);
		const bool chambers = sp && sp->invite;
		if (Spouse(a)) return nullptr;   // a married one does not take you into the bed she shares with her husband
		if (auto loc = a->GetEditorLocation(); loc && !chambers && (loc->HasKeywordString("LocTypeInn") || loc->HasKeywordString("LocTypeCastle") ||
			                                         loc->HasKeywordString("LocTypeJail") || loc->HasKeywordString("LocTypeTemple")))
			return nullptr;
		return HomeDoors(a).second;
	}

	void POpenHome(SFT*, RE::Actor* a, bool open)
	{
		auto cell = HomeCell(a);
		if (!cell) return;
		auto [inner, outer] = HomeDoors(a);
		for (auto d : { inner, outer }) {
			if (!d) continue;
			if (auto lock = d->GetLock(); lock && open) lock->SetLocked(false);
		}
		if (open) {
			g_publicCell = cell->GetFormID();
			g_wasPublic = cell->cellFlags.all(RE::TESObjectCELL::Flag::kPublicArea);
			cell->SetPublic(true);
		} else if (g_publicCell == cell->GetFormID()) {
			if (!g_wasPublic) cell->SetPublic(false);
			g_publicCell = 0;
		}
		spdlog::info("home of {} {} (cell {:08X})", Name(a), open ? "opened" : "closed", cell->GetFormID());
	}

	// fixed info lines (all mod text lives in the DLL, so umlauts reach the UI as UTF-8)
	void PToastKey(SFT*, RE::Actor* a, RE::BSFixedString key)
	{
		const std::string k = Low(key);
		std::string t;
		if (k == "no_prisma") t = "Heartbound: Magelight UI or Prisma UI is missing.";
		else if (k == "no_scene") t = "OStim found no suitable scene for this situation.";
		else if (k == "no_dance") t = "No dance found. Install OBallroom Dancing for OStim Standalone and run Nemesis or Pandora.";
		else if (k == "to_room") t = "{n} takes your hand and leads you upstairs...";
		else if (k == "not_reached") t = "{n} couldn't reach you.";
		else if (k == "gift_none") t = "You didn't give {n} anything.";
		else if (k == "imported") t = "Values imported from ORomance.";
		else if (k == "import_none") t = "No ORomance values found.";
		else if (k == "lovers_comfort") t = "♥ You spent the night together. (Lover's Comfort)";
		else if (k == "cam_free") t = "Camera: free";
		else if (k == "cam_pov") t = "Camera: first person";
		else if (k == "meet_lost") t = "{n} is gone – your date fell through.";
		else if (k == "temple") t = "Wear an Amulet of Mara and speak to {n} to ask for {his} hand.";
		else t = k;
		Toast(a ? Fill(t, a) : t, 0);
	}

	bool PIsAtHome(SFT*, RE::Actor* a)
	{
		auto cell = HomeCell(a);
		return cell && a->GetParentCell() == cell;
	}

	bool Register(RE::BSScript::IVirtualMachine* vm)
	{
		constexpr auto S = "HB_Core";
		vm->RegisterFunction("IsReady", S, IsReady);
		vm->RegisterFunction("GetVersion", S, GetVersion);
		vm->RegisterFunction("Attempt", S, PAttempt);
		vm->RegisterFunction("SceneEnded", S, PSceneEnded);
		vm->RegisterFunction("ReportIntimacy", S, PReportIntimacy);
		vm->RegisterFunction("FirstTime", S, PFirstTime);
		vm->RegisterFunction("Fertility", S, PFertility);
		vm->RegisterFunction("AddJealousy", S, PAddJealousy);
		vm->RegisterFunction("GiftItem", S, PGiftItem);
		vm->RegisterFunction("GiftDone", S, PGiftDone);
		vm->RegisterFunction("Ask", S, PAsk);
		vm->RegisterFunction("SetBusy", S, PSetBusy);
		vm->RegisterFunction("Toast", S, PToast);
		vm->RegisterFunction("Quote", S, PQuote);
		vm->RegisterFunction("GetStage", S, PGetStage);
		vm->RegisterFunction("KeepsFaithful", S, PKeepsFaithful);
		vm->RegisterFunction("GetStat", S, PGetStat);
		vm->RegisterFunction("GetSetting", S, PGetSetting);
		vm->RegisterFunction("SetSetting", S, PSetSetting);
		vm->RegisterFunction("GetBedPartners", S, PGetBedPartners);
		vm->RegisterFunction("ImportORomance", S, PImportORomance);
		vm->RegisterFunction("NeedsImport", S, PNeedsImport);
		vm->RegisterFunction("MarkImported", S, PMarkImported);
		vm->RegisterFunction("SetMeetingSpot", S, PSetMeetingSpot);
		vm->RegisterFunction("DateSpot", S, PDateSpot);
		vm->RegisterFunction("DateSpotName", S, PDateSpotName);
		vm->RegisterFunction("MeetingDone", S, PMeetingDone);
		vm->RegisterFunction("GetMeetingActor", S, PGetMeetingActor);
		vm->RegisterFunction("GetMeetingSpot", S, PGetMeetingSpot);
		vm->RegisterFunction("GetMeetingState", S, PGetMeetingState);
		vm->RegisterFunction("GetMeetingType", S, PGetMeetingType);
		vm->RegisterFunction("GetMeetingHoursLeft", S, PGetMeetingHoursLeft);
		vm->RegisterFunction("Gesture", S, PGesture);
		vm->RegisterFunction("SetInScene", S, PSetInScene);
		vm->RegisterFunction("Attraction", S, PAttraction);
		vm->RegisterFunction("Interested", S, PInterested);
		vm->RegisterFunction("OpenMenu", S, POpenMenu);
		vm->RegisterFunction("SelfTest", S, PSelfTest);
		vm->RegisterFunction("DebugLangScan", S, PDebugLangScan);
		vm->RegisterFunction("DebugQuiet", S, PDebugQuiet);
		vm->RegisterFunction("DebugSet", S, PDebugSet);
		vm->RegisterFunction("DebugInitiative", S, PDebugInitiative);
		vm->RegisterFunction("DebugFriend", S, PDebugFriend);
		vm->RegisterFunction("OpenPerson", S, POpenPerson);
		vm->RegisterFunction("SkyrimNetJson", S, PSkyrimNetJson);
		vm->RegisterFunction("GetConsort", S, PGetConsort);
		vm->RegisterFunction("RealmDeed", S, PRealmDeed);
		vm->RegisterFunction("SkyrimNetCan", S, PSkyrimNetCan);
		vm->RegisterFunction("SkyrimNetDo", S, PSkyrimNetDo);
		vm->RegisterFunction("OpenSleepMenu", S, POpenSleepMenu);
		vm->RegisterFunction("OpenTalk", S, POpenTalk);
		vm->RegisterFunction("HoldStarted", S, PHoldStarted);
		vm->RegisterFunction("HoldEnded", S, PHoldEnded);
		vm->RegisterFunction("TalkingTo", S, PTalkingTo);
		vm->RegisterFunction("DialogueLock", S, PDialogueLock);
		vm->RegisterFunction("TestDoorInto", S, PTestDoorInto);
		vm->RegisterFunction("DebugPad", S, PDebugPad);
		vm->RegisterFunction("CloseMenus", S, PCloseMenus);
		vm->RegisterFunction("IsPromptOpen", S, PIsPromptOpen);
		vm->RegisterFunction("DebugAction", S, PDebugAction);
		vm->RegisterFunction("FrameScene", S, PFrameScene);
		vm->RegisterFunction("SceneCameraByOther", S, PSceneCameraByOther);
		vm->RegisterFunction("DebugBond", S, PDebugBond);
		vm->RegisterFunction("EndSceneCamera", S, PEndSceneCamera);
		vm->RegisterFunction("UserScene", S, PUserScene);
		vm->RegisterFunction("DebugMenu", S, PDebugMenu);
		vm->RegisterFunction("DebugEmote", S, PDebugEmote);
		vm->RegisterFunction("MeetingNotYet", S, PMeetingNotYet);
		vm->RegisterFunction("TalkNow", S, PTalkNow);
		vm->RegisterFunction("LifeInfo", S, PLifeInfo);
		vm->RegisterFunction("WorkPackage", S, PWorkPackage);
		vm->RegisterFunction("SetOff", S, PSetOff);
		vm->RegisterFunction("IsOff", S, PIsOff);
		vm->RegisterFunction("Tr", S, PTr);
		vm->RegisterFunction("KnownActors", S, PKnownActors);
		vm->RegisterFunction("LifeSpot", S, PLifeSpot);
		vm->RegisterFunction("SnapToNavmesh", S, PSnapToNavmesh);
		vm->RegisterFunction("VomitSpray", S, PVomitSpray);
		vm->RegisterFunction("LifeNextBed", S, PLifeNextBed);
		vm->RegisterFunction("WorkReplaces", S, PWorkReplaces);
		vm->RegisterFunction("AtWork", S, PAtWork);
		vm->RegisterFunction("RegisterWorkplace", S, PRegisterWorkplace);
		vm->RegisterFunction("TestReport", S, PTestReport);
		vm->RegisterFunction("Say", S, PSay);
		vm->RegisterFunction("Note", S, PToastKey);
		vm->RegisterFunction("FindHomeDoor", S, PFindHomeDoor);
		vm->RegisterFunction("OpenHome", S, POpenHome);
		vm->RegisterFunction("IsAtHome", S, PIsAtHome);
		return true;
	}

	struct InputSink : RE::BSTEventSink<RE::InputEvent*>
	{
		RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* ev, RE::BSTEventSource<RE::InputEvent*>*) override
		{
			try { UI::ProcessInput(ev); } catch (const std::exception& e) { spdlog::error("input: {}", e.what()); }
			return RE::BSEventNotifyControl::kContinue;
		}
	} g_input;

	// (1.2.2) nothing of ours runs during start-up: the menus and the per-second pass begin with the first game in the world
	void StartOnFirstGame(const char* why)
	{
		static bool started = false;
		if (started) return;
		started = true;
		UI::Init();
		AI::SetInGame();
		spdlog::info("Heartbound started ({})", why);
		// (1.2.9) automated tests in a test copy without a console mod: Data/SKSE/Plugins/Herzensband/selftest.txt holds the mode
		// (0..3); 25 s after the first load the self-test starts by itself. Without the file nothing happens.
		{
			std::error_code ec;
			const std::filesystem::path f = "Data/SKSE/Plugins/Herzensband/selftest.txt";
			if (std::filesystem::exists(f, ec)) {
				int mode = 0;
				std::ifstream(f) >> mode;
				spdlog::info("self-test file found: mode {} in 25 s", mode);
				std::thread([mode] { std::this_thread::sleep_for(std::chrono::seconds(25)); StartSelfTest(mode); }).detach();
			}
		}
		// (1.2.6) Nexus: "I don't hear a single voice". Heartbound's own recordings are not where Skyrim reads them: say so once,
		// on screen and in the log, instead of staying silent (the lines are then shown as text only)
		if (Cfg("voice")) {
			bool found = false;
			std::error_code ec;
			for (const char* f : { "femaleeventoned", "femalesultry", "femaleyoungeager" }) {
				const auto dir = std::filesystem::path("Data/Sound/Voice/Heartbound") / f;
				if (!std::filesystem::is_directory(dir, ec)) continue;
				for (auto& e : std::filesystem::directory_iterator(dir, ec))
					if (e.path().extension() == ".wav") { found = true; break; }
				if (found) break;
			}
			if (found) spdlog::info("voices: Heartbound's recordings found");
			else {
				spdlog::warn("voices: NO recordings found in Data/Sound/Voice/Heartbound - everyone speaks in text only. Is Heartbound installed completely (Sound folder)?");
				std::thread([] {
					std::this_thread::sleep_for(std::chrono::seconds(15));
					if (auto ti = SKSE::GetTaskInterface())
						ti->AddTask([] { Toast("Heartbound: no voice recordings found (Data/Sound/Voice/Heartbound). Lines are shown as text only - please reinstall Heartbound.", 2); spdlog::info("voices: note shown on screen"); });
				}).detach();
			}
		}
	}

	// merchants stock Heartbound's romantic gifts: when you talk to a vendor, the shop chest gets a few
	struct MenuSink : RE::BSTEventSink<RE::MenuOpenCloseEvent>
	{
		std::unordered_map<RE::FormID, int> stockedDay;
		RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* ev, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
		{
			// (1.2.2) a loading screen closed with the player in the world (also 'coc' from the main menu, which sends no load message)
			if (ev && !ev->opening && ev->menuName == RE::LoadingMenu::MENU_NAME)
				if (auto pl = RE::PlayerCharacter::GetSingleton(); pl && pl->GetParentCell()) StartOnFirstGame("loading screen closed");   // the cell, not the 3D: after coc the 3D can follow seconds later
			// (1.2.6) Nexus: "hard freeze when my spouse approached just as I was opening the inventory" - her question was
			// still open behind the inventory, a key there answered it and her hug started inside the paused menu.
			// A game menu opening now closes our question (as a Skyrim dialogue does); the scene itself waits for menus too.
			if (ev && ev->opening)
				for (auto m : { RE::InventoryMenu::MENU_NAME, RE::MagicMenu::MENU_NAME, RE::MapMenu::MENU_NAME, RE::JournalMenu::MENU_NAME,
						 RE::TweenMenu::MENU_NAME, RE::StatsMenu::MENU_NAME, RE::ContainerMenu::MENU_NAME, RE::BarterMenu::MENU_NAME,
						 RE::FavoritesMenu::MENU_NAME, RE::LockpickingMenu::MENU_NAME, RE::BookMenu::MENU_NAME, RE::SleepWaitMenu::MENU_NAME,
						 RE::GiftMenu::MENU_NAME, RE::CraftingMenu::MENU_NAME, RE::TrainingMenu::MENU_NAME })
					if (ev->menuName == m && UI::PromptOpen()) { UI::CloseForInterruption((std::string(m) + " opened").c_str()); break; }
			if (ev && !ev->opening) UI::GameMenuClosed();
			if (!ev || ev->menuName != RE::DialogueMenu::MENU_NAME) return RE::BSEventNotifyControl::kContinue;
			if (!ev->opening) { UI::MenuControls(false); UI::SkyrimDialogueClosed(); return RE::BSEventNotifyControl::kContinue; }
			UI::MenuControls(true);   // (1.4) before anything: what our menu held comes back after this dialogue
			try {
				auto mtm = RE::MenuTopicManager::GetSingleton();
				auto ref = mtm ? mtm->speaker.get() : nullptr;
				auto a = ref ? ref->As<RE::Actor>() : nullptr;
				if (UI::SkyrimDialogueOpened(a)) return RE::BSEventNotifyControl::kContinue;   // (1.1) not a real "Talk"
				UI::CloseForInterruption("Skyrim's own dialogue opened");   // (1.2.2) someone greets you while our menu is open
				// who Skyrim's own dialogue is with - a Heartbound person or anyone else (a gate guard's "Halt!") - for the tests
				spdlog::info("skyrim dialogue opened with {} ({:08X}) - heartbound person {}", a ? Name(a) : "?", a ? a->GetFormID() : 0, a && FindRel(a->GetFormID()) != nullptr);
				auto vf = a ? a->GetVendorFaction() : nullptr;
				auto chest = vf ? vf->vendorData.merchantContainer : nullptr;
				if (!chest) return RE::BSEventNotifyControl::kContinue;
				const int today = static_cast<int>(RE::Calendar::GetSingleton()->GetDaysPassed());
				auto& d = stockedDay[chest->GetFormID()];
				if (d == today + 1) return RE::BSEventNotifyControl::kContinue;
				d = today + 1;
				auto dh = RE::TESDataHandler::GetSingleton();
				const std::string fac = vf->GetFullName() ? vf->GetFullName() : "";
				const std::string ed = vf->GetFormEditorID() ? vf->GetFormEditorID() : "";
				auto has = [&](const char* w) { return fac.find(w) != std::string::npos || ed.find(w) != std::string::npos; };
				const bool jeweler = has("Jewel") || has("Blacksmith") || has("General") || has("Pawn") || has("Fence");
				auto stock = [&](RE::FormID id, int want) {
					auto obj = dh->LookupForm<RE::TESBoundObject>(id, "Herzensband.esp");
					if (!obj) return;
					auto counts = chest->GetInventoryCounts();
					const int have = counts.contains(obj) ? counts[obj] : 0;
					if (have < want) chest->AddObjectToContainer(obj, nullptr, want - have, nullptr);
				};
				stock(0x810, 3);   // red rose
				stock(0x811, 2);   // pralines
				stock(0x812, 1);   // love letter
				if (jeweler) { stock(0x814, 1); stock(0x813, 1); }
				spdlog::info("stocked gifts at {} ({})", GameStr(a->GetDisplayFullName()), ed);
			} catch (const std::exception& e) { spdlog::error("menu sink: {}", e.what()); }
			return RE::BSEventNotifyControl::kContinue;
		}
	} g_menus;

	void OnSave(SKSE::SerializationInterface* s) { SerializeAll(s); }
	void OnLoad(SKSE::SerializationInterface* s) { DeserializeAll(s); }
	void OnRevert(SKSE::SerializationInterface*) { RevertAll(); }

	void OnMessage(SKSE::MessagingInterface::Message* m)
	{
		if (m->type == SKSE::MessagingInterface::kPostLoad) {
			AwwwListen();
			// (1.2.7) Polyglot - In-Game Translation Framework (Skyrim-Slot\Translation-Framework-Spec.md): soft dependency
			LangConnectFramework([](const char*, const char* language, void*) {
				LangFramework(language);
				UI::LangChanged();
			});
		}   // (1.2.4) Awww sends its API at kPostPostLoad
		if (m->type == SKSE::MessagingInterface::kDataLoaded) {
			LangLoad();
			LoadSettings();
			// (1.2.5) a broken file from another mod must never crash the game: each reader on its own, errors only logged
			auto safe = [](const char* what, void (*fn)()) {
				try { fn(); } catch (const std::exception& e) { spdlog::error("{}: skipped after an error ({})", what, e.what()); }
				catch (...) { spdlog::error("{}: skipped after an error", what); }
			};
			safe("scenes", LoadSceneCatalog);
			safe("workplaces", LoadWorkplaces);
			safe("voice packs", LoadVoicePacks);
			safe("profiles", LoadProfiles);
			safe("date spots", LoadDateSpots);
			safe("outfits", LoadOutfits);   // (1.2.5)
			AwwwInit();   // (1.2.4)
			CompatInit();   // (1.2.7)
			RegisterHitSink();
			RegisterDrinkSink();
			VoiceCensus();
			// (1.2.2) the menus (UI::Init) are made when the first save or new game has loaded, not during start-up
			if (auto im = RE::BSInputDeviceManager::GetSingleton()) im->AddEventSink(&g_input);
			if (auto ui = RE::UI::GetSingleton()) ui->AddEventSink<RE::MenuOpenCloseEvent>(&g_menus);
			AI::Start();
			spdlog::info("Herzensband ready");
		} else if (m->type == SKSE::MessagingInterface::kPostLoadGame || m->type == SKSE::MessagingInterface::kNewGame) {
			LangRecheck();   // (1.2.5) before the pages are made
			StartOnFirstGame("first load");
			AI::SetBusy(false);
			UI::inScene = false;
			UI::ShowHudEarly();
			g_lifeResync = true;
			g_holdId = 0;
			ResetDrinks();
			SendEvent("HB_Initiative", "hold_clear", 0.0f, nullptr);
		}
	}
}

#ifndef HB_BUILD17  // the Skyrim 1.7 beta build (native/build17) gets this from the library's plugin rule
using namespace std::literals;
// one DLL for SE 1.5.97 and AE 1.6.x: all game addresses come from the Address Library (no fixed offsets),
// version-dependent structs go through CommonLibSSE-NG's runtime accessors. VR is not supported (Prisma UI/OStim).
SKSEPluginInfo(
	.Version = { 1, 4, 1, 0 },
	.Name = "HerzensbandCore"sv,
	.Author = "LencevioX"sv,
	.SupportEmail = ""sv,
	.StructCompatibility = SKSE::StructCompatibility::Independent,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary
)
#endif

// (1.2.7) for Realmforge (GetProcAddress on HerzensbandCore.dll): FormID of the player's partner or spouse at court, 0 = none
extern "C" __declspec(dllexport) std::uint32_t Heartbound_GetConsort() { return HB::ConsortId(); }

extern "C" __declspec(dllexport) bool SKSEPlugin_Load(const SKSE::LoadInterface* skse)
{
	if (skse->IsEditor()) return false;
#ifdef HB_BUILD17
	// (1.2.1) the Skyrim 1.7 beta DLL is built for 1.7 only: on 1.5.97 / 1.6 it stays out (the normal SE-AE download is for those)
	if (skse->RuntimeVersion() < REL::Version(1, 7, 0, 0)) return false;
#endif
	if (REL::Module::IsVR()) return false;
	SKSE::Init(skse);
	if (auto l = spdlog::default_logger()) { l->set_level(spdlog::level::info); l->flush_on(spdlog::level::info); }
	auto serial = SKSE::GetSerializationInterface();
	serial->SetUniqueID('HZBD');
	serial->SetSaveCallback(OnSave);
	serial->SetLoadCallback(OnLoad);
	serial->SetRevertCallback(OnRevert);
	SKSE::GetPapyrusInterface()->Register(Register);
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	spdlog::info("Herzensband {} loaded (game {})", kVersion, REL::Module::get().version().string());
	return true;
}
