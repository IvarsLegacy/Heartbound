// Legende (reputation / morality / titles) - optional link. Without LegendeCore.dll nothing here does anything.
//  out:  ModEvent HB_StageChanged (sender NPC, num new stage, str old stage)
//        ModEvent HB_Infidelity   (sender betrayed partner, str FormID hex of the other, num 1 seen / 0 not seen)
//        ModEvent HB_FriendChanged (sender NPC, str friends / good / close / best / ended / more, num friendship level 0..3)  (1.1)
//        Legende_SetPersonal  - our own bond, so her judgement comes from experience before hearsay
//        Legende_RecordActAbout - (1.1) partner_mistreated / heart_broken / devoted_partner / friend_betrayed, about = the person it was done to
//  in:   Legende_GetRelationshipMod(2) - reputation nudges charm, attraction, friendliness, initiative and first impressions (weighted, capped)
//        Legende_GetHeardStories - (1.1) the relationship stories one NPC has seen or heard: each changes {his} view of you once
#include "HB.h"
#include <Windows.h>
#include <set>

namespace HB
{
	namespace
	{
		using SetPersonalFn = void (*)(std::uint32_t, float, float, float, std::int32_t);
		using GetModFn = bool (*)(std::uint32_t, float*);
		using RecordActFn = std::uint32_t (*)(const char*, float);
		// (1.1) agreed with Legende 22.12. - layout must match LegendeAPI.h
		struct Story
		{
			std::uint32_t deedId;
			char act[24];
			float strength;
			float day;
			std::uint32_t about;
			std::uint8_t witnessed;
			std::uint8_t pad[3];
		};
		static_assert(sizeof(Story) == 44);
		using GetMod2Fn = bool (*)(std::uint32_t, float*, std::int32_t);
		using GetStoriesFn = std::int32_t (*)(std::uint32_t, Story*, std::int32_t);
		using RecordAboutFn = std::uint32_t (*)(const char*, float, std::uint32_t);

		struct Api
		{
			SetPersonalFn setPersonal = nullptr;
			GetModFn getMod = nullptr;
			RecordActFn recordAct = nullptr;
			GetMod2Fn getMod2 = nullptr;
			GetStoriesFn getStories = nullptr;
			RecordAboutFn recordAbout = nullptr;
		};

		const Api& L()
		{
			static Api api = [] {
				Api x;
				if (HMODULE m = GetModuleHandleA("LegendeCore.dll")) {
					x.setPersonal = reinterpret_cast<SetPersonalFn>(GetProcAddress(m, "Legende_SetPersonal"));
					x.getMod = reinterpret_cast<GetModFn>(GetProcAddress(m, "Legende_GetRelationshipMod"));
					x.recordAct = reinterpret_cast<RecordActFn>(GetProcAddress(m, "Legende_RecordAct"));
					x.getMod2 = reinterpret_cast<GetMod2Fn>(GetProcAddress(m, "Legende_GetRelationshipMod2"));
					x.getStories = reinterpret_cast<GetStoriesFn>(GetProcAddress(m, "Legende_GetHeardStories"));
					x.recordAbout = reinterpret_cast<RecordAboutFn>(GetProcAddress(m, "Legende_RecordActAbout"));
				}
				spdlog::info("legende: {} (personal {}, reputation {}, friendliness {}, stories {}, acts about {})", x.getMod || x.setPersonal ? "LegendeCore.dll found" : "not installed - nothing to link",
					x.setPersonal != nullptr, x.getMod != nullptr, x.getMod2 != nullptr, x.getStories != nullptr, x.recordAbout != nullptr);
				return x;
			}();
			return api;
		}

		double RealNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

		struct Cached { LegendeMod m; double at = -1e9; };
		std::unordered_map<RE::FormID, Cached> cache;
		std::mutex cacheLock;

		struct Sent { std::int32_t stage; float aff, trust; };
		std::unordered_map<RE::FormID, Sent> sent;   // what Legende last heard (not saved: after a load everything is sent once, without events)
		std::mutex sentLock;

		// (1.1) stories already taken to heart: (npc, deed) - saved with the game
		std::set<std::pair<RE::FormID, std::uint32_t>> heard;
		std::unordered_map<RE::FormID, double> lastHeard;   // not saved: when we last asked Legende about this person
		std::mutex heardLock;
		double lastRumourToast = -99.0;
		float C(float v) { return std::clamp(v, 0.0f, 100.0f); }
		bool t_prude(RE::Actor* a) { const int p = GetTraits(a).pers; return p == kShy || p == kDevoted || p == kProud; }   // who frowns on it most
	}

	bool LegendeLoaded() { return L().getMod || L().setPersonal; }

	LegendeMod GetLegendeMod(RE::Actor* a)
	{
		LegendeMod m;
		if (!a || !L().getMod) return m;
		const double rn = RealNow();
		{
			std::scoped_lock l(cacheLock);
			if (auto it = cache.find(a->GetFormID()); it != cache.end() && rn - it->second.at < 5.0) return it->second.m;
		}
		float out[7] = { 0, 0, 1, 0, 0, 0, 0 };
		const bool got = L().getMod2 ? L().getMod2(a->GetFormID(), out, 7) : L().getMod(a->GetFormID(), out);
		if (got) {
			m.friendliness = std::clamp(out[6] * std::clamp(out[5], 0.0f, 1.0f), -12.0f, 12.0f);   // (1.1) reputation as a mate, apart from romance
			const float w = std::clamp(out[5], 0.0f, 1.0f);
			// reputation opens or closes doors - it never overrules Heartbound
			m.charm = std::clamp(out[0] * w, -10.0f, 10.0f);
			m.attraction = std::clamp(out[1] * w, -12.0f, 12.0f);
			m.initiative = std::clamp(1.0f + (out[2] - 1.0f) * w, 0.4f, 1.6f);
			m.aff0 = out[3];
			m.trust0 = out[4];
			m.weight = w;
			m.valid = true;
		}
		std::scoped_lock l(cacheLock);
		cache[a->GetFormID()] = { m, rn };
		return m;
	}

	void LegendeFirstMeeting(RE::Actor* a, Rel& r)
	{
		const auto m = GetLegendeMod(a);
		if (!m.valid || m.weight <= 0.0f) return;
		// what she has heard of you colours the first impression - by at most 15 points either way
		r.aff = std::clamp(r.aff + std::clamp((m.aff0 - r.aff) * m.weight, -15.0f, 15.0f), 0.0f, 100.0f);
		r.trust = std::clamp(r.trust + std::clamp((m.trust0 - r.trust) * m.weight, -15.0f, 15.0f), 0.0f, 100.0f);
		spdlog::info("legende: first meeting {} - reputation sets aff {:.0f} trust {:.0f}", Name(a), r.aff, r.trust);
	}

	// a bond born this session: its starting point is the moment it is created, so every later change is an event
	void LegendeBaseline(RE::Actor* a, const Rel& r)
	{
		if (!a || !LegendeLoaded()) return;
		{
			std::scoped_lock l(sentLock);
			if (!sent.try_emplace(a->GetFormID(), Sent{ r.stage, r.aff, r.trust }).second) return;
		}
		if (L().setPersonal) L().setPersonal(a->GetFormID(), r.aff, r.trust, r.together, r.stage);
	}

	void LegendeInfidelity(RE::Actor* betrayed, RE::Actor* other, bool seen)
	{
		if (!betrayed || !other) return;
		char hex[16];
		std::snprintf(hex, sizeof(hex), "%08X", other->GetFormID());
		spdlog::info("legende: infidelity - {} betrayed with {} ({})", Name(betrayed), Name(other), seen ? "seen" : "unseen");
		SendEvent("HB_Infidelity", hex, seen ? 1.0f : 0.0f, betrayed);
	}

	// every 2 s from the tick: stage changes become an event, real changes of the bond go to Legende
	void LegendeTick()
	{
		static double next = 0;
		const double rn = RealNow();
		if (rn < next) return;
		next = rn + 2.0;
		const auto rels = AllRels();   // first, without sentLock: GetRel holds g_lock while it sets a baseline
		std::scoped_lock l(sentLock);
		for (auto& [id, r] : rels) {
			auto it = sent.find(id);
			if (it == sent.end()) {
				sent[id] = { r->stage, r->aff, r->trust };
				if (L().setPersonal) L().setPersonal(id, r->aff, r->trust, r->together, r->stage);
				continue;
			}
			Sent& s = it->second;
			if (s.stage != r->stage) {
				auto a = RE::TESForm::LookupByID<RE::Actor>(id);
				spdlog::info("legende: stage {} {} -> {}", a ? Name(a) : "?", s.stage, r->stage);
				if (a) SendEvent("HB_StageChanged", std::to_string(s.stage), static_cast<float>(r->stage), a);
			}
			if (s.stage != r->stage || std::abs(s.aff - r->aff) >= 3.0f || std::abs(s.trust - r->trust) >= 3.0f) {
				s = { r->stage, r->aff, r->trust };
				if (L().setPersonal) L().setPersonal(id, r->aff, r->trust, r->together, r->stage);
			}
		}
	}

	void LegendeAct(const char* act, float amount, RE::Actor* about)
	{
		if (!act || HBOff()) return;   // (1.1) prepared for removal: Legende hears nothing new from Heartbound
		const std::uint32_t id = about ? about->GetFormID() : 0;
		std::uint32_t deed = 0;
		if (L().recordAbout) deed = L().recordAbout(act, amount, id);
		else if (L().recordAct) deed = L().recordAct(act, amount);
		else return;
		spdlog::info("legende: act {} {:.1f} about {} -> deed {}", act, amount, about ? Name(about) : "-", deed);
	}

	void LegendeHearStories(RE::Actor* a, Rel& r, double minDays, bool quiet)
	{
		if (!a || !L().getStories) return;
		const RE::FormID id = a->GetFormID();
		const double now = Now();
		{
			std::scoped_lock l(heardLock);
			auto it = lastHeard.find(id);
			if (it != lastHeard.end() && now - it->second < minDays) return;
			lastHeard[id] = now;
		}
		Story st[16]{};
		const int n = std::clamp(static_cast<int>(L().getStories(id, st, 16)), 0, 16);
		float worst = 0.0f;
		std::string worstAbout;
		for (int i = 0; i < n; ++i) {
			const Story& s = st[i];
			{
				std::scoped_lock l(heardLock);
				if (!heard.insert({ id, s.deedId }).second) continue;   // each story counts once
			}
			const std::string act(s.act, strnlen(s.act, sizeof(s.act)));
			const float k = std::clamp(s.strength, 0.0f, 1.0f);
			auto ab = s.about ? RE::TESForm::LookupByID<RE::Actor>(s.about) : nullptr;
			const bool self = s.about == id;
			// how close {he} is to the one it happened to: {his} husband or wife counts double
			float tie = 1.0f;
			if (ab && !self) { if (auto sp = Spouse(a); sp && ab->GetActorBase() == sp) tie = 2.0f; }
			const bool partner = r.stage >= kPartner;
			float hurt = 0.0f;   // how badly this colours {his} view of you
			if (act == "infidelity" || act == "affair_discovered") {
				if (s.witnessed) continue;   // what {he} saw with {his} own eyes Heartbound has already counted
				if (self && partner) {
					// {he} learns it from the talk of the town: the same as finding out
					r.jeal = C(r.jeal + 40.0f * k); r.trust = C(r.trust - 25.0f * k);
					if (r.jeal >= 55.0f) r.confrontPending = true;
					hurt = 30.0f * k;
				} else {
					r.trust = C(r.trust - 10.0f * k * tie); r.aff = C(r.aff - 4.0f * k * tie);
					if (partner) { r.jeal = C(r.jeal + 20.0f * k); r.trust = C(r.trust - 10.0f * k); }   // you cheat on others too?
					hurt = (partner ? 20.0f : 14.0f) * k * tie;
				}
			} else if (act == "partner_mistreated" || act == "friend_betrayed") {
				if (self) continue;   // {he} was there - Heartbound counted it when it happened
				r.trust = C(r.trust - 12.0f * k * tie); r.aff = C(r.aff - 6.0f * k * tie);
				if (act == "partner_mistreated") r.fear = C(r.fear + 5.0f * k * tie);
				hurt = 18.0f * k * tie;
			} else if (act == "heart_broken" || act == "friendship_ended") {
				if (self) continue;
				r.trust = C(r.trust - 5.0f * k * tie); r.aff = C(r.aff - 3.0f * k * tie);
				if (act == "heart_broken" && InterestAllowed(a)) r.desire = C(r.desire - 4.0f * k);
				hurt = 8.0f * k * tie;
			} else if (act == "affair_married") {
				// you slept with someone's wife or husband: worst for that spouse's people
				if (self) continue;
				r.trust = C(r.trust - 10.0f * k * tie); r.aff = C(r.aff - 4.0f * k * tie);
				if (partner) { r.jeal = C(r.jeal + 15.0f * k); r.trust = C(r.trust - 8.0f * k); }
				hurt = 14.0f * k * tie;
			} else if (act == "public_indecency") {
				r.trust = C(r.trust - 4.0f * k);
				if (!partner && t_prude(a)) r.aff = C(r.aff - 3.0f * k);
				hurt = 4.0f * k;
			} else if (act == "divorce_or_breakup") {
				if (self) continue;
				r.trust = C(r.trust - 3.0f * k);
			} else if (act == "marriage") {
				if (self) continue;
				if (!partner && (r.secret || (r.stage == kSmitten && InterestAllowed(a)))) { r.desire = C(r.desire - 10.0f * k); hurt = 6.0f * k; }   // {his} heart sinks
				else r.trust = C(r.trust + 2.0f * k);
			} else if (act == "friend_praise") {
				if (self) continue;
				r.trust = C(r.trust + 3.0f * k); r.aff = C(r.aff + 1.0f * k);
			} else if (act == "devoted_partner" || act == "best_friend") {
				if (self) continue;
				r.trust = C(r.trust + 6.0f * k); r.aff = C(r.aff + 2.0f * k);
			} else {
				continue;
			}
			spdlog::info("legende: {} heard '{}' (deed {}, strength {:.2f}, about {}, witnessed {}) -> aff {:.0f} trust {:.0f} jeal {:.0f}",
				Name(a), act, s.deedId, k, ab ? Name(ab) : "-", s.witnessed, r.aff, r.trust, r.jeal);
			if (hurt > worst) { worst = hurt; worstAbout = ab && !self ? Name(ab) : std::string(); }
		}
		if (quiet || worst < 6.0f || !InReach(a, 1500.0f) || now - lastRumourToast < 0.1) return;
		lastRumourToast = now;
		if (r.friendMode && r.fLevel >= 2 && InReach(a, 300.0f))   // a close friend tells you straight
			Quote(a, worstAbout.empty() ? "People are talking about you. Not kindly. Just so you know." : Tf("People are talking about you and {0}. Not kindly. Just so you know.", { worstAbout }), 6);
		else
			Toast(Fill("{n} has heard what people say about you - and looks at you differently.", a), 2);
	}

	void LegendeSaveStories(SKSE::SerializationInterface* s)
	{
		std::scoped_lock l(heardLock);
		if (!s->OpenRecord('HBST', 1)) return;
		const std::uint32_t n = static_cast<std::uint32_t>(heard.size());
		s->WriteRecordData(n);
		for (auto& [id, deed] : heard) { s->WriteRecordData(id); s->WriteRecordData(deed); }
	}

	void LegendeLoadStories(SKSE::SerializationInterface* s)
	{
		std::scoped_lock l(heardLock);
		heard.clear();
		std::uint32_t n = 0;
		s->ReadRecordData(n);
		for (std::uint32_t i = 0; i < n; ++i) {
			RE::FormID id = 0, nid = 0;
			std::uint32_t deed = 0;
			s->ReadRecordData(id);
			s->ReadRecordData(deed);
			if (s->ResolveFormID(id, nid)) heard.insert({ nid, deed });
		}
		spdlog::info("legende: {} heard stories remembered", heard.size());
	}

	void LegendeReset()
	{
		{
			std::scoped_lock l(heardLock);
			heard.clear();
			lastHeard.clear();
		}
		{
			std::scoped_lock l(sentLock);
			sent.clear();
		}
		std::scoped_lock l(cacheLock);
		cache.clear();
	}
}
