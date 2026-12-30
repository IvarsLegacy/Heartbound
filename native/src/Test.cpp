// Herzensband - in-game self-test. Console: cgf "HB_Core.SelfTest" 0   (1 = also play a kiss scene with the nearest NPC)
// Every result is a line starting with "TEST" in Herzensband.log. Changes nothing permanent except relationship
// entries for the NPCs it looks at (only in memory until the game is saved - tests never save).
#include "HB.h"

#include <chrono>
#include <thread>

namespace HB
{
	namespace
	{
		std::atomic<bool> running{ false };

		template <class F>
		void Main(F&& f)
		{
			std::atomic<bool> done{ false };
			SKSE::GetTaskInterface()->AddTask([&] { try { f(); } catch (const std::exception& e) { spdlog::error("TEST exception {}", e.what()); } done = true; });
			for (int i = 0; i < 200 && !done; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(25));
		}
		void Sleep(double s) { std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(s * 1000))); }

		bool JsonBalanced(const std::string& s)
		{
			int depth = 0;
			bool str = false, esc = false;
			for (char c : s) {
				if (str) {
					if (esc) esc = false;
					else if (c == '\\') esc = true;
					else if (c == '"') str = false;
					continue;
				}
				if (c == '"') str = true;
				else if (c == '{' || c == '[') ++depth;
				else if (c == '}' || c == ']') { if (--depth < 0) return false; }
			}
			return depth == 0 && !str;
		}
	}

	void StartSelfTest(int withScene)
	{
		if (running.exchange(true)) return;
		std::thread([withScene] {
			int fails = 0;
			auto check = [&](bool ok, const std::string& what) { spdlog::info("TEST {} {}", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; };
			spdlog::info("TEST ===== Heartbound self-test start =====");
			RE::FormID nearest = 0;
			Main([&] {
				std::scoped_lock l(Lock());
				check(UI::Ready(), "UI views: " + UI::ViewState());
				std::vector<std::pair<std::string, int>> parts;
				const float charm = Charm(&parts);
				std::string ps;
				for (auto& [k, v] : parts) ps += k + " " + std::to_string(v) + ", ";
				check(charm >= 0 && charm <= 100, "charm " + std::to_string(static_cast<int>(charm)) + " (" + ps + ")");
				std::vector<std::pair<std::string, int>> mp;
				const float menace = Menace(&mp);
				std::string ms;
				for (auto& [k, v] : mp) ms += k + " " + std::to_string(v) + ", ";
				check(menace >= 0 && menace <= 100, "menace " + std::to_string(static_cast<int>(menace)) + " (" + ms + ") hair style " + std::to_string(HairStyle()));
				auto nearby = AI::NearbyActors(3000.0f);
				check(true, "romanceable NPCs nearby: " + std::to_string(nearby.size()));
				std::ranges::sort(nearby, [](RE::Actor* a, RE::Actor* b) {
					auto p = RE::PlayerCharacter::GetSingleton()->GetPosition();
					return a->GetPosition().GetDistance(p) < b->GetPosition().GetDistance(p);
				});
				int n = 0;
				for (auto a : nearby) {
					if (n++ >= 6) break;
					if (!nearest) nearest = a->GetFormID();
					const auto t = GetTraits(a);
					Rel& r = GetRel(a);
					std::string ch;
					for (auto act : { "talk", "compliment", "flirt", "hug", "kiss", "intimate", "date", "relationship", "bed" }) {
						const int c = Chance(a, act);
						ch += std::string(act) + "=" + (c < 0 ? "-" : std::to_string(c)) + " ";
					}
					check(true, std::format("{} {:08X} {} pers={} likes={} orient={} libido={} | stage={} aff={:.0f} trust={:.0f} desire={:.0f} | attraction={:.0f} interest={} | {}",
						Name(a), a->GetFormID(), IsFemale(a) ? "F" : "M", PersName(t.pers), CatName(t.likes), t.orient, t.libido,
						StageName(r.stage, IsFemale(a)), r.aff, r.trust, r.desire, Attraction(a), InterestAllowed(a), ch));
				}
				for (auto pg : { "main", "people", "gestures", "settings", "help", "cat:Initiative", "cat:Display" }) {
					auto j = UI::DebugPage(pg, 0);
					check(JsonBalanced(j) && j.size() > 50, std::string("page ") + pg + " json " + std::to_string(j.size()) + " bytes");
				}
				if (nearest) {
					auto j = UI::DebugPage("person", nearest);
					check(JsonBalanced(j) && j.find("\"type\":\"person\"") != std::string::npos, "page person json " + std::to_string(j.size()) + " bytes");
				}
				check(!Fill("{n} smiles at {him}, {his} eyes on {himself}.", nearby.empty() ? nullptr : nearby[0]).empty(), "pronoun fill");
				Toast("♥ Heartbound self-test: toast", 1);
				UI::SetGuide("♥ Self-test · guide line");
			});
			if (withScene == 3) {   // (1.2.9) limits on gains from other mods, with the nearest person (values put back afterwards)
				Main([&] {
					auto a = nearest ? RE::TESForm::LookupByID<RE::Actor>(nearest) : nullptr;
					check(a != nullptr, "limits: someone nearby");
					if (!a) return;
					Rel saved;
					{ std::scoped_lock l(Lock()); Rel& r = GetRel(a); saved = r; r.stage = std::max(r.stage, static_cast<int>(kFriend)); r.initAllowed = true; r.aff = 40; r.trust = 40; r.desire = 40; }
					auto aff = [&] { std::scoped_lock l(Lock()); return GetRel(a).aff; };
					// SkyrimNet: asked just now -> no; three game hours ago -> yes
					{ std::scoped_lock l(Lock()); GetRel(a).lastInit = Now(); }
					check(!AI::SkyrimNetAction(a, "hug", false), "limits: SkyrimNet refuses right after a request");
					{ std::scoped_lock l(Lock()); GetRel(a).lastInit = Now() - 3.0 / 24.0; }
					const bool later = AI::SkyrimNetAction(a, "hug", false);
					check(later, std::string("limits: SkyrimNet allows it three game hours later") + (later ? "" : " (see 'skyrimnet:' line for the reason)"));
					// Aftercare bath: the first counts, the second the same day does not
					float a0 = aff(); SceneEnded(a, "bath"); float a1 = aff(); SceneEnded(a, "bath"); float a2 = aff();
					check(a1 > a0 && a2 == a1, std::format("limits: bath {:.1f} -> {:.1f} -> {:.1f} (only the first counts)", a0, a1, a2));
					// Awwww: three kisses count, the fourth the same day does not
					std::string ks;
					float prev = aff(); int up = 0;
					for (int i = 0; i < 4; ++i) { AwwwTestTouch(a, "kiss"); const float v = aff(); if (v > prev) ++up; ks += std::format("{:.1f} ", v); prev = v; }
					check(up == 3, "limits: Awwww kisses " + ks + "(3 count, the 4th not)");
					{ std::scoped_lock l(Lock()); GetRel(a) = saved; }
				});
				spdlog::info("TEST ===== Heartbound self-test end (limits) - {} failed =====", fails);
				running = false;
				return;
			}
			if (withScene == 2) {   // quiet: only who is around (tests that check something else, no menu pages on screen)
				Sleep(1.0);
				Main([&] { UI::SetGuide(""); });
				spdlog::info("TEST ===== Heartbound self-test end (quiet) - {} failed =====", fails);
				running = false;
				return;
			}
			Sleep(2.5);
			Main([&] { UI::SetGuide(""); UI::OpenMain(); });
			Sleep(2.0);
			check(UI::MenuOpen(), "menu opens");
			UI::PadInput("down");
			Sleep(0.4);
			UI::PadInput("down");
			Sleep(0.4);
			UI::PadInput("a");   // gestures page
			Sleep(1.0);
			UI::PadInput("b");
			Sleep(0.6);
			UI::CloseMenu();
			Sleep(1.0);
			check(!UI::MenuOpen(), "menu closes");
			// Papyrus round trip: HB_Main answers with HB_Core.TestReport lines
			Main([&] {
				auto a = nearest ? RE::TESForm::LookupByID<RE::Actor>(nearest) : nullptr;
				SendEvent("HB_Test", withScene ? "scene" : "", 0, a);
			});
			Sleep(withScene ? 30.0 : 6.0);
			spdlog::info("TEST ===== Heartbound self-test end: {} failure(s) (Papyrus lines are reported separately) =====", fails);
			running = false;
		}).detach();
	}
}
