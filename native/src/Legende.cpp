// Legende (reputation / morality / titles) - optional link. Without LegendeCore.dll nothing here does anything.
//  out:  ModEvent HB_StageChanged (sender NPC, num new stage, str old stage)
//        ModEvent HB_Infidelity   (sender betrayed partner, str FormID hex of the other, num 1 seen / 0 not seen)
//        Legende_SetPersonal  - our own bond, so her judgement comes from experience before hearsay
//  in:   Legende_GetRelationshipMod - reputation nudges charm, attraction, initiative and first impressions (weighted, capped)
#include "HB.h"
#include <Windows.h>

namespace HB
{
	namespace
	{
		using SetPersonalFn = void (*)(std::uint32_t, float, float, float, std::int32_t);
		using GetModFn = bool (*)(std::uint32_t, float*);
		using RecordActFn = std::uint32_t (*)(const char*, float);

		struct Api
		{
			SetPersonalFn setPersonal = nullptr;
			GetModFn getMod = nullptr;
			RecordActFn recordAct = nullptr;
		};

		const Api& L()
		{
			static Api api = [] {
				Api x;
				if (HMODULE m = GetModuleHandleA("LegendeCore.dll")) {
					x.setPersonal = reinterpret_cast<SetPersonalFn>(GetProcAddress(m, "Legende_SetPersonal"));
					x.getMod = reinterpret_cast<GetModFn>(GetProcAddress(m, "Legende_GetRelationshipMod"));
					x.recordAct = reinterpret_cast<RecordActFn>(GetProcAddress(m, "Legende_RecordAct"));
				}
				spdlog::info("legende: {} (personal {}, reputation {})", x.getMod || x.setPersonal ? "LegendeCore.dll found" : "not installed - nothing to link",
					x.setPersonal != nullptr, x.getMod != nullptr);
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
		float out[6] = { 0, 0, 1, 0, 0, 0 };
		if (L().getMod(a->GetFormID(), out)) {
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

	void LegendeReset()
	{
		{
			std::scoped_lock l(sentLock);
			sent.clear();
		}
		std::scoped_lock l(cacheLock);
		cache.clear();
	}
}
