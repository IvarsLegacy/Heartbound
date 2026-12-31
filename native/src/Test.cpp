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
		spdlog::info("TEST self-test requested ({})", withScene);
		spdlog::default_logger()->flush_on(spdlog::level::info);   // (1.2.9) a test writes every line at once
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
			if (withScene == 7) {   // (1.4) banter: a remark to you, two partners talking, nobody else talking
				std::vector<RE::FormID> two;
				std::vector<Rel> saved;
				for (int tries = 0; tries < 20; ++tries) {   // after loading, the people of the inn often sit or play a scene: wait until two are free
					std::vector<RE::FormID> found;
					Main([&] {
						auto p = RE::PlayerCharacter::GetSingleton();
						auto around = AI::NearbyActors(900.0f);
						std::ranges::sort(around, [p](RE::Actor* a, RE::Actor* b) { return a->GetPosition().GetDistance(p->GetPosition()) < b->GetPosition().GetDistance(p->GetPosition()); });
						for (auto a : around) {
							if (found.size() == 2) break;
							const bool free = AI::ActorFreePub(a, true);   // banter: someone sitting at the table may talk too
							auto st = a->AsActorState();
							spdlog::info("TEST banter: candidate {} {:.0f} away, free {} (sit {}, scene {})", Name(a), a->GetPosition().GetDistance(p->GetPosition()), free,
								st ? static_cast<int>(st->GetSitSleepState()) : -1, a->GetCurrentScene() != nullptr);
							if (free) found.push_back(a->GetFormID());
						}
					});
					if (found.size() == 2) { two = found; break; }
					Sleep(3.0);
				}
				Main([&] {
					std::scoped_lock l(Lock());
					for (auto id : two) {
						auto a = RE::TESForm::LookupByID<RE::Actor>(id);
						Rel& r = GetRel(a);
						saved.push_back(r);
						r.stage = kPartner; r.content = 75.0f; r.heartbroken = false; r.movedOn = false; r.jeal = 0.0f; r.fear = 0.0f;
					}
				});
				check(two.size() == 2, std::format("banter: two people free to talk nearby ({})", two.size()));
				auto rel = [](RE::FormID id) { return FindRel(id); };
				if (two.size() == 2) {
					std::string res;
					Main([&] { std::scoped_lock l(Lock()); res = AI::BanterTest(0); });
					check(res == "remark", "banter: a partner says something to you (" + res + ")");
					Sleep(6.0);
					Main([&] { std::scoped_lock l(Lock()); res = AI::BanterTest(1); });
					check(res == "exchange", "banter: two partners talk to each other (" + res + ")");
					bool left = true;
					for (int i = 0; i < 30 && left; ++i) { Sleep(1.0); Main([&] { left = AI::BanterQueued(); }); }
					check(!left, "banter: the whole exchange was said, line after line");
					Sleep(4.0);
					Main([&] { std::scoped_lock l(Lock()); if (Rel* r = rel(two[0])) r->content = 25.0f; if (Rel* r = rel(two[1])) r->stage = kFriend; res = AI::BanterTest(0); });
					check(res == "remark", "banter: an unhappy partner says something too (" + res + ") - see the line above: one of the sad ones");
					Sleep(6.0);
					Main([&] { std::scoped_lock l(Lock()); if (Rel* r = rel(two[0])) r->stage = kFriend; res = AI::BanterTest(0); });
					check(res != "remark", "banter: a friend who is no partner says nothing (" + res + ")");
					Main([&] { std::scoped_lock l(Lock()); res = AI::BanterTest(1); });
					check(res != "exchange", "banter: no exchange without two partners (" + res + ")");
					// (1.4) Skyrim's own lines: the sound must come out of the player's voice archive
					size_t lines = 0;
					Main([&] { lines = AI::BanterGameLines(); });
					check(lines > 200, std::format("banter: Skyrim's own lines in the table ({})", lines));
					std::string heard;
					for (auto ext : { ".wav", ".fuz", ".xwm" }) {
						std::string path;
						bool playing = false;
						Main([&] { if (auto a = RE::TESForm::LookupByID<RE::Actor>(two[0])) path = AI::BanterGameTest(a, ext); });
						Sleep(0.8);
						Main([&] { playing = VoicePlaying(RE::TESForm::LookupByID<RE::Actor>(two[0])); });
						spdlog::info("TEST banter: Skyrim line {} sounds: {}", path, playing);
						if (playing) { heard = path; break; }
						Sleep(0.5);
					}
					check(!heard.empty(), "banter: one of Skyrim's own lines sounds (" + heard + ")");
					Main([&] { std::scoped_lock l(Lock()); for (size_t i = 0; i < two.size(); ++i) if (Rel* r = rel(two[i])) *r = saved[i]; });
				}
				spdlog::info("TEST ===== Heartbound self-test end (banter) - {} failed =====", fails);
				spdlog::default_logger()->flush();
				running = false;
				return;
			}
			if (withScene == 9) {   // (1.4) Nexus: third person, hold E for the menu, leave it - the camera was zoomed in
				const RE::FormID who = nearest;
				check(who != 0, "zoom: someone nearby");
				for (int legacy : { 1, 0 }) {
					std::string z0, z1, z2, on;
					Main([&] { UI::CamTest(nullptr, legacy ? 6 : 5); UI::CamTest(nullptr, 0); });
					Sleep(2.0);
					Main([&] { UI::CamTest(nullptr, 1); });
					Sleep(1.5);
					Main([&] { z0 = UI::CamTest(nullptr, 4); UI::CamTest(RE::TESForm::LookupByID<RE::Actor>(who), 7); });   // the real menu, as with E held
					Sleep(3.0);
					Main([&] { on = UI::CamTest(nullptr, 4); UI::CamTest(nullptr, 8); });   // and closed as the player closes it
					Sleep(0.3);
					Main([&] { z1 = UI::CamTest(nullptr, 4); });
					Sleep(3.0);
					Main([&] { z2 = UI::CamTest(nullptr, 4); });
					spdlog::info("TEST zoom {}: before {} | camera {} | 0.3 s after {} | 3 s after {}", legacy ? "OLD" : "NEW", z0, on, z1, z2);
					if (!legacy) check(on.starts_with("not third") && z0.starts_with("0.60") && z2.starts_with("0.60 0.60") && z2.ends_with("fov " + z0.substr(z0.size() - 2)), "zoom: back at your own zoom and view after the menu (" + z2 + ")");
				}
				{   // the menu closes while the game is paused by something that is no Skyrim menu - then the pause ends
					std::string z0, z1, z2;
					Main([&] { UI::CamTest(nullptr, 5); UI::CamTest(nullptr, 0); });
					Sleep(2.0);
					Main([&] { UI::CamTest(nullptr, 1); });
					Sleep(1.5);
					Main([&] { z0 = UI::CamTest(nullptr, 4); UI::CamTest(RE::TESForm::LookupByID<RE::Actor>(who), 7); });
					Sleep(3.0);
					Main([&] { UI::CamTest(nullptr, 9); UI::CamTest(nullptr, 8); });
					Sleep(1.5);
					Main([&] { z1 = UI::CamTest(nullptr, 4); UI::CamTest(nullptr, 10); });
					Sleep(2.0);
					Main([&] { z2 = UI::CamTest(nullptr, 4); });
					spdlog::info("TEST zoom PAUSED: before {} | closed in the pause {} | pause over {}", z0, z1, z2);
					check(z2.starts_with("0.60 0.60") && z2.ends_with("fov " + z0.substr(z0.size() - 2)), "zoom: back after a pause without a Skyrim menu (" + z2 + ")");
				}
				Main([&] { UI::CamTest(nullptr, 5); });
				spdlog::info("TEST ===== Heartbound self-test end (zoom) - {} failed =====", fails);
				spdlog::default_logger()->flush();
				running = false;
				return;
			}
			if (withScene == 8) {   // (1.4) Nexus: the notes covered the compass - every position once, a picture is taken of each
				int old = 0;
				Main([&] { old = Cfg("toastPos"); });
				for (int pos = 0; pos <= 4; ++pos) {
					int now = -1;
					Main([&] { SetCfg("toastPos", pos); now = Cfg("toastPos"); Toast(std::format("Heartbound note - position {}", pos), 0); Toast("\"I have seen you around.\"", 5); });
					check(now == pos, std::format("position {} set ({})", pos, now));
					spdlog::info("TEST pos {} shown", pos);
					Sleep(6.0);
				}
				Main([&] { SetCfg("toastPos", old); });
				spdlog::info("TEST ===== Heartbound self-test end (positions) - {} failed =====", fails);
				spdlog::default_logger()->flush();
				running = false;
				return;
			}
			if (withScene == 6) {   // (1.3.1) user: the same edge cases with every mod. A partnership that ends here (she breaks up,
				// "forget everything") must not come back by itself - tested with Skyrim's own marriage, the one outside source of
				// "partner again" the bare test copy has (Amorous Adventures / On Demand are not installed there)
				const RE::FormID who = nearest;
				Rel saved{};
				bool wasWed = false;
				auto married = RE::TESForm::LookupByID<RE::TESFaction>(0xC6472);
				auto with = [&](auto f) { Main([&] { if (auto a = RE::TESForm::LookupByID<RE::Actor>(who)) { std::scoped_lock l(Lock()); f(a, GetRel(a)); } }); };
				check(who && married, "ended: someone nearby, PlayerMarriedFaction there");
				if (who && married) {
					int st = 0, wp = 0, ws = 0, aa = 0;
					with([&](RE::Actor* a, Rel& r) { saved = r; wasWed = a->IsInFaction(married); a->AddToFaction(married, 0); });   // a Skyrim wedding
					Sleep(3.0);
					with([&](RE::Actor*, Rel& r) { st = r.stage; wp = r.wasPartner; ws = r.wedSeen; });
					check(st == kMarried && wp && ws, std::format("ended: Skyrim's wedding taken over (stage {}, partner seen {}, wedding seen {})", st, wp, ws));
					with([&](RE::Actor*, Rel& r) { r.stage = kFriend; r.desire = 10.0f; });   // {he} breaks up: "Then we are finished." (no broken heart)
					Sleep(3.0);
					with([&](RE::Actor*, Rel& r) { st = r.stage; wp = r.wasPartner; aa = r.aaImported; });
					check(st == kFriend, std::format("ended: after {}'s own breakup not married again by itself (stage {})", Name(RE::TESForm::LookupByID<RE::Actor>(who)), st));
					check(!wp && aa == 1, std::format("ended: the breakup reached the other mods (partner seen {}, taken-over mark {})", wp, aa));
					with([&](RE::Actor*, Rel& r) { r.stage = kMarried; });   // together again
					Sleep(3.0);
					with([&](RE::Actor* a, Rel&) { ForgetEverything(a); });
					Sleep(3.0);
					with([&](RE::Actor*, Rel& r) { st = r.stage; ws = r.wedSeen; aa = r.aaImported; });
					check(st < kPartner && ws, std::format("ended: after \"forget everything\" not married again by itself (stage {}, wedding seen {})", st, ws));
					check(aa == 2 || aa == 0, std::format("ended: \"forget everything\" reached the other mods (mark {}: 2 = just forgotten, 0 = out of their lover factions, open again)", aa));
					with([&](RE::Actor* a, Rel& r) { if (!wasWed) a->AddToFaction(married, -1); r = saved; });
				}
				spdlog::info("TEST ===== Heartbound self-test end (ended) - {} failed =====", fails);
				spdlog::default_logger()->flush();
				running = false;
				return;
			}
			if (withScene == 5) {   // (1.3.1) the race behind "E dead after a hug": the yes gives E back 0.6 s later, OStim starts the scene
				// after 0.5 s (E still locked), Heartbound hears of it later still - and OStim locks E again at the scene's end
				auto actOn = [] { bool on = false; Main([&] { auto cm = RE::ControlMap::GetSingleton(); on = cm && cm->IsActivateControlsEnabled(); }); return on; };
				check(actOn(), "race: E free at the start");
				Main([] { UI::BlockActivate(true); });
				check(!actOn(), "race: the question locks E");
				Sleep(1.0);
				Main([] { UI::BlockActivate(false); });   // the yes
				Sleep(0.5);
				const bool atOStimStart = actOn();   // what OStim sees when it starts the scene
				Sleep(0.4);
				check(actOn(), std::string("race: E given back 0.6 s after the yes (OStim saw E ") + (atOStimStart ? "free" : "locked") + ")");
				Sleep(0.3);
				Main([] { UI::inScene = true; UI::SceneControls(true); });   // Heartbound hears of the scene (~1.2 s after the yes, as in the log)
				Main([] { if (auto cm = RE::ControlMap::GetSingleton()) cm->ToggleControls(RE::ControlMap::UEFlag::kActivate, false, false); });   // OStim's scene
				Sleep(3.0);
				Main([] { UI::inScene = false; UI::SceneControls(false); });   // the end: OStim puts back "locked", what it saw at its start
				Sleep(0.5);
				check(!actOn(), "race: right after the scene E is locked (as OStim left it)");
				Sleep(4.5);
				check(actOn(), "race: E works again 5 s after the scene");
				Main([] { if (auto cm = RE::ControlMap::GetSingleton(); cm && !cm->IsActivateControlsEnabled()) cm->ToggleControls(RE::ControlMap::UEFlag::kActivate, true, false); });
				spdlog::info("TEST ===== Heartbound self-test end (race) - {} failed =====", fails);
				spdlog::default_logger()->flush();
				running = false;
				return;
			}
			if (withScene == 4) {   // (1.3.1) Nexus/user: E dead after a hug someone asked for. She asks, we say yes, OStim hugs - E must work after
				RE::Actor* who = nullptr;
				Rel saveW;
				Main([&] {
					for (auto b : AI::NearbyActors(3000.0f)) {
						Rel s; { std::scoped_lock l(Lock()); Rel& rb = GetRel(b); s = rb; rb.stage = std::max(rb.stage, static_cast<int>(kFriend)); rb.initAllowed = true; rb.lastInit = Now() - 3.0 / 24.0; }
						if (AI::SkyrimNetAction(b, "hug", false)) { who = b; saveW = s; break; }
						std::scoped_lock l(Lock()); GetRel(b) = s;
					}
					if (who) AI::SkyrimNetAction(who, "hug", true);
				});
				check(who != nullptr, std::string("hug question: someone free to ask") + (who ? std::string(" (") + Name(who) + ")" : ""));
				auto actOn = [] { bool on = false; Main([&] { auto cm = RE::ControlMap::GetSingleton(); auto pc = RE::PlayerControls::GetSingleton();
					on = cm && cm->IsActivateControlsEnabled() && !(pc && pc->activateHandler && pc->activateHandler->disabled); }); return on; };
				if (who) {
					double w = 0; while (!UI::PromptOpen() && w < 90) { Sleep(0.5); w += 0.5; }
					check(UI::PromptOpen(), std::format("hug question asked after {:.0f} s", w));
					if (UI::PromptOpen()) {
						check(!actOn(), "E locked while the question is open");
						Sleep(2.0);
						UI::PadInput("a");
						w = 0; while (!UI::inScene && w < 20) { Sleep(0.25); w += 0.25; }
						check(UI::inScene, std::format("hug scene started {:.1f} s after yes", w));
						w = 0; while (UI::inScene && w < 90) { Sleep(0.5); w += 0.5; }
						check(!UI::inScene, std::format("hug scene ended after {:.0f} s", w));
						Sleep(5.0);
						check(actOn(), "E works 5 s after the hug (she lingers)");
						Sleep(20.0);
						check(actOn(), "E works 25 s after the hug (goodbye said)");
					}
					Main([&] { std::scoped_lock l(Lock()); GetRel(who) = saveW; });
				}
				spdlog::info("TEST ===== Heartbound self-test end (hug) - {} failed =====", fails);
				spdlog::default_logger()->flush();
				running = false;
				return;
			}
			if (withScene == 3) {   // (1.2.9) limits on gains from other mods, with the nearest person (values put back afterwards)
				Main([&] {
					auto a = nearest ? RE::TESForm::LookupByID<RE::Actor>(nearest) : nullptr;
					check(a != nullptr, "limits: someone nearby");
					if (!a) return;
					Rel saved;
					{ std::scoped_lock l(Lock()); Rel& r = GetRel(a); saved = r; r.stage = std::max(r.stage, static_cast<int>(kFriend)); r.initAllowed = true; r.aff = 40; r.trust = 40; r.desire = 40; }
					auto aff = [&] { std::scoped_lock l(Lock()); return GetRel(a).aff; };
					// SkyrimNet: someone free to ask (not behind a counter or sitting) - three game hours ago -> yes, just now -> no
					RE::Actor* sn = nullptr;
					for (auto b : AI::NearbyActors(3000.0f)) {
						Rel saveB; { std::scoped_lock l(Lock()); Rel& rb = GetRel(b); saveB = rb; rb.stage = std::max(rb.stage, static_cast<int>(kFriend)); rb.initAllowed = true; rb.lastInit = Now() - 3.0 / 24.0; }
						if (AI::SkyrimNetAction(b, "hug", false)) { sn = b; break; }
						std::scoped_lock l(Lock()); GetRel(b) = saveB;
					}
					check(sn != nullptr, std::string("limits: SkyrimNet allows it three game hours later") + (sn ? std::string(" (") + Name(sn) + ")" : " - nobody free nearby, see the 'skyrimnet:' lines"));
					if (sn) {
						{ std::scoped_lock l(Lock()); GetRel(sn).lastInit = Now(); }
						check(!AI::SkyrimNetAction(sn, "hug", false), "limits: SkyrimNet refuses right after a request");
						{ std::scoped_lock l(Lock()); GetRel(sn).lastInit = Now() - 3.0 / 24.0; }
					}
					// Aftercare bath: the first counts, the second the same day does not
					float a0 = aff(); SceneEnded(a, "bath"); float a1 = aff(); SceneEnded(a, "bath"); float a2 = aff();
					check(a1 > a0 && a2 == a1, std::format("limits: bath {:.1f} -> {:.1f} -> {:.1f} (only the first counts)", a0, a1, a2));
					// Awwww: three kisses count, the fourth the same day does not
					std::string ks;
					float prev = aff(); int up = 0;
					for (int i = 0; i < 4; ++i) { AwwwTestTouch(a, "kiss"); const float v = aff(); if (v > prev) ++up; ks += std::format("{:.1f} ", v); prev = v; }
					check(up == 3, "limits: Awwww kisses " + ks + "(3 count, the 4th not)");
					// (1.3) the voice picked on {his} page: every installed voice in turn, each one used and heard; automatic again at the end
					{
						const auto npc = a->GetActorBase();
						const auto list = VoiceChoices(npc && npc->GetSex() == RE::SEX::kFemale);
						const char* autoF = AutoVoiceFolder(a);
						int good = 0;
						std::string seen;
						for (auto& c : list) {
							{ std::scoped_lock l(Lock()); GetRel(a).voicePick = VoiceHash(c.folder); }
							const char* f = VoiceFolderOf(a);
							const bool same = f && std::strcmp(f, c.folder) == 0;
							const float secs = same ? Speak(a, "How thoughtful of you.") : 0.0f;
							if (same && secs > 0.0f) ++good;
							seen += std::format("{}={} ", c.name, same ? (secs > 0.0f ? "ok" : "no recording") : "not used");
						}
						check(!list.empty() && good == static_cast<int>(list.size()), std::format("voice pick: {} of {} voices used and heard ({})", good, list.size(), seen));
						{ std::scoped_lock l(Lock()); GetRel(a).voicePick = 0; }
						const char* back = VoiceFolderOf(a);
						check(back == autoF || (back && autoF && std::strcmp(back, autoF) == 0), std::format("voice pick: automatic again ({})", autoF ? autoF : "silent"));
					}
					{ std::scoped_lock l(Lock()); GetRel(a) = saved; }
				});
				// (1.2.9) the hearts over {his} head (compliment, flirt): pictures before, while and after show whether anything stays on screen
				for (auto k : { "hearts", "heart", "hearts", "broken" }) {
					Main([&] { if (auto a = nearest ? RE::TESForm::LookupByID<RE::Actor>(nearest) : nullptr) UI::EmoteSym(a, k); });
					Sleep(0.9);
				}
				spdlog::info("TEST hearts sent");
				spdlog::info("TEST ===== Heartbound self-test end (limits) - {} failed =====", fails);
				spdlog::default_logger()->flush();   // info lines are buffered: the results must be on disk even if the game is closed right after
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
