// Herzensband - (1.2.7) optional links to three OStim companions. Without them nothing here does anything.
//   OSL Aroused (OSLAroused.dll, Nexus 65454): its arousal colours what Heartbound's people want right now - initiatives
//     and the chance they say yes use "felt desire" = 70 % Heartbound's grown desire + 30 % arousal. Heartbound's own
//     moments that OSL cannot see (a flirt, a compliment, a talk that goes wrong) nudge arousal a little. OStim scenes are
//     left to OSL itself, so nothing counts twice, and the two values never write each other back.
//   (1.2.8) SLO Aroused NG (SexLabAroused.esm + SexlabArousedNG.dll, Nexus 151502): read only - its arousal faction
//     (sla_Arousal 0x3FC36, rank 0..100, kept by its own scan of the people near you) colours desire the same way.
//     Heartbound never writes to it; its own OStim plugin raises and lowers arousal in scenes.
//   OStim Afterglow & Desires (OStimAfterglow.esp, Nexus 196178): its hearts (devotion faction) make a partner come to
//     you a little more often; while Afterglow sends someone to you, or {he} still has a pillow-talk hint or a gift for
//     you, Heartbound waits. Heartbound's own milestones go to Afterglow from Papyrus (HB_Afterglow.psc).
//   Post-Scene Aftercare (TMS_ImmersiveAftermath.esp, Nexus 166148): HB_Main waits for its bath and bed, the partner
//     bathes along; AftercareBath() tells whether the bath runs.
// All reads happen on the game's main thread (per-second pass, menu, Papyrus natives).
#include "HB.h"

namespace HB
{
	namespace
	{
		using GetFn = float (*)(RE::Actor*);
		using ModFn = float (*)(RE::Actor*, float, bool);
		GetFn g_oslGet = nullptr;
		RE::TESFaction* g_slaArousal = nullptr;   // (1.2.8) SLO Aroused NG / SexLab Aroused: rank = arousal
		ModFn g_oslMod = nullptr;
		RE::TESFaction* g_agDevotion = nullptr;   // 0x929 rank = hearts 1..5 (only with Afterglow's "Stay the Night" on)
		RE::TESFaction* g_agApproach = nullptr;   // 0xA2F while Afterglow sends {him} to you
		RE::TESFaction* g_agPillow = nullptr;     // 0x973 rank > 0: a pillow-talk hint today
		RE::TESFaction* g_agGift = nullptr;       // 0x999 member: holds a gift for you
		RE::SpellItem* g_bath = nullptr;          // 0x801 TMS_BathStateSpell, on the player while the bath runs
		bool g_looked = false;

		int Rank(RE::Actor* a, RE::TESFaction* f)
		{
			if (!a || !f || !a->IsInFaction(f)) return -1;
			return a->GetFactionRank(f, a->IsPlayerRef());
		}
	}

	void CompatInit()
	{
		if (g_looked) return;
		g_looked = true;
		if (auto m = GetModuleHandleW(L"OSLAroused.dll")) {
			g_oslGet = reinterpret_cast<GetFn>(GetProcAddress(m, "GetArousalExt"));      // float (Actor*) - read without updating its clock
			g_oslMod = reinterpret_cast<ModFn>(GetProcAddress(m, "ModifyArousalExt"));   // float (Actor*, float, bool sendEvent)
			spdlog::info("compat: OSL Aroused found (read {}, write {})", g_oslGet ? "yes" : "no", g_oslMod ? "yes" : "no");
		}
		if (auto dh = RE::TESDataHandler::GetSingleton()) {
			if (!g_oslGet) {   // OSL Aroused brings a stub of the same file - its own reader comes first
				g_slaArousal = dh->LookupForm<RE::TESFaction>(0x3FC36, "SexLabAroused.esm");
				if (g_slaArousal) spdlog::info("compat: SLO Aroused NG / SexLab Aroused found (arousal read from its faction)");
			}
			g_agDevotion = dh->LookupForm<RE::TESFaction>(0x929, "OStimAfterglow.esp");
			g_agApproach = dh->LookupForm<RE::TESFaction>(0xA2F, "OStimAfterglow.esp");
			g_agPillow = dh->LookupForm<RE::TESFaction>(0x973, "OStimAfterglow.esp");
			g_agGift = dh->LookupForm<RE::TESFaction>(0x999, "OStimAfterglow.esp");
			g_bath = dh->LookupForm<RE::SpellItem>(0x801, "TMS_ImmersiveAftermath.esp");
		}
		if (g_agDevotion || g_agApproach) spdlog::info("compat: OStim Afterglow & Desires found");
		if (g_bath) spdlog::info("compat: Post-Scene Aftercare found");
	}

	bool OslThere() { return g_oslGet != nullptr || g_slaArousal != nullptr; }

	float OslArousal(RE::Actor* a)
	{
		if ((!g_oslGet && !g_slaArousal) || !a || !Cfg("oslAroused") || HBOff()) return -1.0f;
		const float v = g_oslGet ? g_oslGet(a) : static_cast<float>(Rank(a, g_slaArousal));   // -1: not scanned yet
		return (v >= 0.0f && v <= 100.0f) ? v : -1.0f;
	}

	void OslNudge(RE::Actor* a, float by, const char* why)
	{
		if (!g_oslMod || !a || !Cfg("oslAroused") || HBOff() || by == 0.0f) return;
		const RE::FormID id = a->GetFormID();
		const std::string w = why ? why : "";
		// outside Heartbound's lock and on the main thread, wherever it is called from
		SKSE::GetTaskInterface()->AddTask([id, by, w] {
			if (auto x = RE::TESForm::LookupByID<RE::Actor>(id)) {
				const float now = g_oslMod(x, by, true);
				spdlog::info("compat: OSL arousal of {} {:+.0f} ({}) -> {:.0f}", Name(x), by, w, now);
			}
		});
	}

	float FeltDesire(RE::Actor* a, const Rel& r)
	{
		const float ar = OslArousal(a);
		return ar < 0.0f ? r.desire : std::clamp(r.desire * 0.7f + ar * 0.3f, 0.0f, 100.0f);
	}

	int AgHearts(RE::Actor* a)
	{
		if (!Cfg("afterglow") || HBOff()) return -1;
		return Rank(a, g_agDevotion);
	}

	bool AgBusy(RE::Actor* a)
	{
		if (!Cfg("afterglow") || HBOff()) return false;
		return Rank(a, g_agApproach) >= 0 || Rank(a, g_agPillow) > 0 || Rank(a, g_agGift) >= 0;
	}

	// (1.2.7) SkyrimNet decorator "hb_relationship": what its AI is told about you and {him}. English on purpose - it goes
	// into the AI's prompt, not on screen. Feelings as words and numbers; "known": false for someone Heartbound never met.
	std::string SkyrimNetJson(RE::Actor* a)
	{
		auto esc = [](std::string s) { std::string o; for (char c : s) { if (c == '"' || c == '\\') o += '\\'; o += c; } return o; };
		if (!a || HBOff() || !Cfg("skyrimnet")) return "{\"known\":false}";
		std::scoped_lock l(Lock());
		Rel* r = FindRel(a->GetFormID());
		if (!r) return "{\"known\":false}";
		const bool f = IsFemale(a);
		const double now = Now();
		std::string stage = r->friendMode ? "Friend (agreed to stay friends)" : StageName(r->stage, f);
		if (r->secret && r->stage == kSmitten) stage = "Secretly in love";
		if (r->affair && r->stage < kPartner) stage += ", secret affair";
		auto word = [](float v, const char* lo, const char* mid, const char* hi) { return v >= 70 ? hi : v >= 35 ? mid : lo; };
		std::string feel = std::string(word(r->aff, "distant", "fond of", "deeply attached to")) + " the player";
		if (r->jeal >= 50) feel += ", jealous right now";
		if (now - r->lastHurt < 1.0) feel += ", still hurt by the player";
		if (r->fear >= 40) feel += ", afraid of the player";
		if (r->heartbroken) feel += ", heartbroken";
		if (r->movedOn) feel += ", has moved on";
		std::string s = "{\"known\":true,\"stage\":\"" + esc(stage) + "\",\"stageLevel\":" + std::to_string(r->stage) +
			",\"partner\":" + (r->stage >= kPartner && !r->friendMode ? "true" : "false") +
			",\"affection\":" + std::to_string(std::lround(r->aff)) + ",\"trust\":" + std::to_string(std::lround(r->trust)) +
			",\"desire\":" + std::to_string(std::lround(r->desire)) + ",\"jealousy\":" + std::to_string(std::lround(r->jeal)) +
			",\"fear\":" + std::to_string(std::lround(r->fear)) + ",\"mood\":\"" + MoodKey(*r) + "\",\"feelings\":\"" + esc(feel) + "\"" +
			",\"personality\":\"" + PersName(GetTraits(a).pers) + "\",\"kisses\":" + std::to_string(r->kisses) + ",\"nights\":" + std::to_string(r->nights);
		if (r->stage >= kPartner && r->partnerSince > -1e8) s += ",\"daysTogether\":" + std::to_string(static_cast<int>(now - r->partnerSince));
		if (Spouse(a)) s += ",\"marriedToSomeoneElse\":true";
		s += "}";
		return s;
	}


	// ------------------------------------------------------------------ Realmforge (1.2.7, our own mod, no masters)
	// Realmforge shows "Consort: <name>" at the player's own court; every deed of the ruler comes as ModEvent
	// "Realmforge_Deed" (HB_Main -> RealmDeed). Partners care: pride, worry, a little affection up or down.
	RE::FormID ConsortId()
	{
		std::scoped_lock l(Lock());
		RE::FormID best = 0;
		int bestStage = -1;
		float bestAff = -1.0f;
		for (auto& [id, r] : AllRels()) {
			if (!r || r->stage < kPartner || r->friendMode || r->movedOn) continue;
			if (r->stage > bestStage || (r->stage == bestStage && r->aff > bestAff)) { best = id; bestStage = r->stage; bestAff = r->aff; }
		}
		return best;
	}

	void RealmDeed(const std::string& deed)
	{
		if (HBOff() || !Cfg("realmforge")) return;
		struct Say { RE::Actor* a; const char* line; };
		std::vector<Say> say;
		float d = 0.0f;
		const char* line = nullptr;
		if (deed == "realm_founded") { d = 4.0f; line = "You did it. A realm of your own - I'm so proud of you."; }
		else if (deed == "became_jarl") { d = 4.0f; line = "A Jarl... and still mine. I'll never get used to that."; }
		else if (deed == "city_conquered") { d = 2.0f; line = "Another city under your banner. Just come home safe."; }
		else if (deed == "city_negotiated") { d = 3.0f; line = "Won with words instead of blood. That's why I love you."; }
		else if (deed == "prisoner_pardoned" || deed == "taxes_lowered") d = 1.0f;
		else if (deed == "city_plundered" || deed == "prisoner_executed") { d = -2.0f; line = "Was that really necessary?"; }
		else if (deed == "city_lost" || deed == "siege_lost") line = "We lost the city... but you're alive. That's all that matters to me.";
		else return;
		{
			std::scoped_lock l(Lock());
			for (auto& [id, r] : AllRels()) {
				if (!r || r->stage < kPartner || r->friendMode || r->movedOn) continue;
				auto a = RE::TESForm::LookupByID<RE::Actor>(id);
				const int pers = a ? GetTraits(a).pers : -1;
				float dd = d;
				if (d < 0 && (pers == kCommanding || pers == kDomineering || pers == kProud)) dd = 0.0f;   // hard natures do not mind
				r->aff = std::clamp(r->aff + dd, 0.0f, 100.0f);
				if (a && line && (dd != 0.0f || d >= 0.0f) && InReach(a, 600.0f)) say.push_back({ a, line });
				spdlog::info("realmforge: {} - {} affection {:+.0f}", deed, a ? Name(a) : "?", dd);
			}
		}
		if (!say.empty()) Quote(say.front().a, say.front().line, 1);   // the one beside you says it
	}

	bool AftercareBath()
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		return g_bath && p && p->HasSpell(g_bath);
	}
}
