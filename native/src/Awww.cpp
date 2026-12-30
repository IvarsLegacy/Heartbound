// Herzensband - (1.2.4) optional link to "Awwww - Interactive Touch" (Awww.esp / Awww.dll, Nexus 199040, its API for mod authors).
// Without Awww nothing here does anything.
//   1. who you are to each other: Heartbound puts its people in Awww's relationship faction (0x807 Awww.esp) - partner,
//      fiance(e), spouse and friends-with-benefits rank 3 (lover), friends rank 1; everyone else stays Awww's own decision
//   2. touches count: a kiss, a hug, "Sit with me" through Awww raise affection and desire like Heartbound's own gestures,
//      and a partner who sees you kiss someone else is jealous
//   3. saying no: someone who is hurt or jealous right now refuses kisses and hugs - Awww shows Heartbound's reason
#include "HB.h"
#include "AwwwApi.h"

namespace HB
{
	namespace
	{
		const AwwwApi::InterfaceV1* g_api = nullptr;
		RE::TESFaction* g_fac = nullptr;
		bool g_looked = false;
		std::unordered_map<RE::FormID, bool> g_refused;   // refusal we set
		std::atomic<bool> g_scene{ false };               // an Awww scene runs

		float C(float v) { return std::clamp(v, 0.0f, 100.0f); }
		float Mul() { return Cfg("difficulty") == 0 ? 1.4f : (Cfg("difficulty") == 2 ? 0.7f : 1.0f); }
		void Up(float& v, float d) { v = C(v + d * Mul()); }

		std::string Key(const std::string& s, const char* k)
		{
			const std::string pat = std::string(k) + "=";
			for (size_t p = 0; p < s.size();) {
				const size_t e = s.find(';', p);
				const std::string part = s.substr(p, e == std::string::npos ? std::string::npos : e - p);
				if (part.starts_with(pat)) return part.substr(pat.size());
				if (e == std::string::npos) break;
				p = e + 1;
			}
			return {};
		}
		int Num(const std::string& s, const char* k) { const auto v = Key(s, k); return v.empty() ? 0 : std::atoi(v.c_str()); }

		bool On() { return g_fac && Cfg("awww") && !HBOff(); }

		// rank 3 lover, 1 friend, -1 = Awww decides (not in the faction)
		int WantRank(const Rel& r)
		{
			if (r.movedOn || r.heartbroken) return -1;
			if (r.stage >= kPartner || r.fwb) return 3;
			if (r.friendMode || r.stage == kFriend) return 1;
			return -1;
		}
		bool Upset(const Rel& r) { return r.jeal >= 50.0f || (Now() - r.lastHurt) < (2.0 / 24.0); }   // jealous, or hurt in the last two hours

		struct Sink : RE::BSTEventSink<SKSE::ModCallbackEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const SKSE::ModCallbackEvent* ev, RE::BSTEventSource<SKSE::ModCallbackEvent>*) override
			{
				if (!ev || !g_fac) return RE::BSEventNotifyControl::kContinue;
				if (!On() && std::string_view(ev->eventName.c_str()) != "Awww_SceneEnded") return RE::BSEventNotifyControl::kContinue;
				const std::string_view name = ev->eventName.c_str();
				if (name == "Awww_SceneStarted") { g_scene = true; return RE::BSEventNotifyControl::kContinue; }
				if (name == "Awww_SceneEnded") g_scene = false;
				if (!On()) return RE::BSEventNotifyControl::kContinue;
				if (name != "Awww_TouchStarted" && name != "Awww_SceneEnded") return RE::BSEventNotifyControl::kContinue;
				auto a = ev->sender ? ev->sender->As<RE::Actor>() : nullptr;
				if (!a) return RE::BSEventNotifyControl::kContinue;
				// on the game's main thread, whichever thread Awww sent from (Heartbound looks at who is nearby)
				const RE::FormID id = a->GetFormID();
				const std::string s = ev->strArg.c_str();
				const bool touch = name == "Awww_TouchStarted";
				const float num = ev->numArg;
				SKSE::GetTaskInterface()->AddTask([id, s, touch, num] {
					auto who = RE::TESForm::LookupByID<RE::Actor>(id);
					if (!who || !On()) return;
					if (touch) Touch(who, Key(s, "touch"), static_cast<int>(num));
					else SceneEnded(who, s, num);
				});
				return RE::BSEventNotifyControl::kContinue;
			}

			static void Touch(RE::Actor* a, const std::string& touch, int n)
			{
				if (n != 1) return;   // the first of each kind per scene counts - patting for an hour is no shortcut
				const bool kiss = touch == "kiss" || touch == "french" || touch == "peck";
				const bool hug = touch == "hug" || touch == "lap" || touch == "sit";
				bool report = false;
				{
					std::scoped_lock l(Lock());
					Rel* r = FindRel(a->GetFormID());
					if (!r) return;   // someone Heartbound does not know yet: Awww alone
					const double now = Now();
					r->lastSeen = now;
					// (1.2.9) Nexus: relationships grew too fast - many short Awww scenes counted again and again.
					// Each kind of touch now raises the values at most three times a game day per person.
					static std::unordered_map<std::string, std::pair<int, int>> today;   // person+kind -> (game day, count)
					auto& [day, cnt] = today[std::format("{:08X}", a->GetFormID()) + (kiss ? "k" : hug ? "h" : touch)];
					if (day != static_cast<int>(now)) { day = static_cast<int>(now); cnt = 0; }
					const float g = ++cnt > 3 ? 0.0f : 1.0f;   // 0: still a kiss or a hug, but it no longer raises anything today
					if (kiss) { Up(r->aff, 1.5f * g); Up(r->desire, (touch == "french" ? 5.0f : 3.0f) * g); r->kisses++; r->lastKiss = now; report = true; }
					else if (hug) { Up(r->aff, 1.5f * g); Up(r->trust, 1.0f * g); r->hugs++; r->lastHug = now; }
					else if (touch == "caress" || touch == "chin" || touch == "thigh") { Up(r->aff, 1.0f * g); Up(r->desire, 1.5f * g); }
					else if (touch == "poke" || touch == "pinch" || touch == "flick" || touch == "boop") {
						const int p = GetTraits(a).pers;
						if (p == kPlayful || p == kBold || p == kPassionate) Up(r->aff, 0.8f * g);
						else if (p == kProud || p == kDomineering || p == kAloof) r->aff = C(r->aff - 0.8f);
					} else Up(r->aff, 0.5f * g);   // pat, ears, feet up: a little closeness
					spdlog::info("awww: {} - {} (affection {:.0f}, desire {:.0f}{})", Name(a), touch, r->aff, r->desire, g > 0.0f ? "" : ", counted enough today");
					UpdateStage(a, *r);
				}
				if (report) ReportIntimacy(a, 1);   // partners nearby see it like Heartbound's own kiss
			}

			static void SceneEnded(RE::Actor* a, const std::string& s, float seconds)
			{
				std::scoped_lock l(Lock());
				Rel* r = FindRel(a->GetFormID());
				if (!r) return;
				r->together += std::min(seconds, 600.0f) / 3600.0f;   // time close together
				const int rough = Num(s, "rough"), gentle = Num(s, "gentle");
				const int p = GetTraits(a).pers;
				if (rough > gentle + 2 && p != kPlayful && p != kBold) { r->aff = C(r->aff - 2.0f); r->trust = C(r->trust - 1.0f); }
				spdlog::info("awww: scene with {} ended ({}, {:.0f} s, gentle {} rough {})", Name(a), Key(s, "end"), seconds, gentle, rough);
			}
		} g_sink;
	}

	void AwwwListen()
	{
		// (1.2.4) without Awww installed SKSE logs the listener as an error - only listen when its DLL is there
		std::error_code ec;
		if (!std::filesystem::exists("Data/SKSE/Plugins/Awww.dll", ec)) return;
		if (auto m = SKSE::GetMessagingInterface())
			m->RegisterListener("Awww", [](SKSE::MessagingInterface::Message* msg) {
				if (msg && msg->type == AwwwApi::kInterfaceMessage && msg->dataLen == sizeof(void*) && msg->data) {
					auto* i = *static_cast<const AwwwApi::InterfaceV1* const*>(msg->data);
					if (i && i->version >= 1 && i->size >= sizeof(AwwwApi::InterfaceV1)) g_api = i;
				}
			});
	}

	void AwwwInit()
	{
		if (g_looked) return;
		g_looked = true;
		if (auto dh = RE::TESDataHandler::GetSingleton()) g_fac = dh->LookupForm<RE::TESFaction>(0x807, "Awww.esp");
		if (!g_fac) return;
		if (auto src = SKSE::GetModCallbackEventSource()) src->AddEventSink(&g_sink);
		spdlog::info("awww: Awwww - Interactive Touch found (faction {:08X}, API {})", g_fac->GetFormID(), g_api ? "yes" : "no - older Awww");
	}

	// from the per-second pass (main thread, Heartbound's lock held)
	void AwwwTestTouch(RE::Actor* a, const char* touch) { if (a) decltype(g_sink)::Touch(a, touch, 1); }

	void AwwwSync()
	{
		if (!g_fac) return;
		const bool on = On();
		for (auto& [id, r] : AllRels()) {
			const int want = on ? WantRank(*r) : -1;
			if (r->awwwRank != want) {   // only ranks Heartbound set itself are changed or taken back
				if (auto a = RE::TESForm::LookupByID<RE::Actor>(id)) {
					a->AddToFaction(g_fac, static_cast<std::int8_t>(want));   // -1 = not a member: Awww decides again
					spdlog::info("awww: {} is now {} to Awww", Name(a), want == 3 ? "a lover" : want == 1 ? "a friend" : "Awww's own call");
					r->awwwRank = want;
				}
			}
			if (!g_api) continue;
			const bool no = on && WantRank(*r) != -1 && Upset(*r);
			if (auto f = g_refused.find(id); (f != g_refused.end() && f->second) == no) continue;
			if (no) {
				auto a = RE::TESForm::LookupByID<RE::Actor>(id);
				const std::string why = a ? Fill(r->jeal >= 50.0f ? "{n} is jealous - not now." : "{n} is still hurt.", a) : "";
				g_api->Refuse(id, "kisses hug lap sit", why.c_str(), 0.0f);
			} else g_api->Allow(id, "kisses hug lap sit");
			g_refused[id] = no;
		}
	}

	// another save: what we set there is set again
	bool AwwwSceneActive() { return g_scene; }

	void AwwwReset()
	{
		g_refused.clear();
		g_scene = false;
	}
}
