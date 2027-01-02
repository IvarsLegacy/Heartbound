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
			if (withScene == 11 || withScene == 12 || withScene == 13 || withScene == 15) {   // main game: wait until the save is really loaded and people stand around
				for (int i = 0; i < 420; ++i) {
					bool ready = false;
					Main([&] {
						auto ui = RE::UI::GetSingleton(); auto p = RE::PlayerCharacter::GetSingleton();
						ready = ui && !ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) && p && p->Is3DLoaded() && !AI::NearbyActors(3000.0f).empty();
					});
					if (ready) break;
					Sleep(1.0);
				}
				Sleep(15.0);
			}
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
			if (withScene == 15) {   // (1.4, Nexus) OStim's own key: Heartbound keeps out of the scene and leaves OStim's free camera setting alone
				RE::FormID who = 0;
				Main([&] {   // the closest bond nearby: a kiss must make sense with {him}
					float best = -1;
					std::scoped_lock l(Lock());
					for (auto a : AI::NearbyActors(1500.0f)) if (auto r = FindRel(a->GetFormID()); r && r->aff > best && !a->IsPlayerTeammate()) { best = r->aff; who = a->GetFormID(); }
					if (!who) who = nearest;
				});
				check(who != 0, "ostim cam: someone nearby");
				auto dh = RE::TESDataHandler::GetSingleton();
				auto fc = dh->LookupForm<RE::TESGlobal>(0xDDE, "OStim.esp");
				auto sel = dh->LookupForm<RE::TESGlobal>(0xDA7, "OStim.esp");
				const float old = fc ? fc->value : -1.0f, oldSel = sel ? sel->value : -1.0f;
				// OStim's own questions at the start of a scene ("who else joins?", "dom or sub?") - a player answers them, the test has them off
				std::vector<std::pair<RE::TESGlobal*, float>> asks;
				for (RE::FormID q : { 0xE45u, 0xDF3u, 0xDF4u, 0xDF5u }) if (auto g = dh->LookupForm<RE::TESGlobal>(q, "OStim.esp")) asks.push_back({ g, g->value });
				auto fcv = [&] { float v = -1; Main([&] { v = fc ? fc->value : -1.0f; }); return v; };
				RE::NiPoint3 p0{};
				Main([&] {
					if (sel) sel->value = 0;   // no furniture question in the test (put back below)
					for (auto& [g, v] : asks) g->value = 0;
					if (fc) fc->value = 0;     // a player who switched OStim's free camera off
					SendEvent("HB_Test", "stop_ostim", 0, nullptr);
				});
				Sleep(5.0);
				Main([&] { p0 = RE::PlayerCharacter::GetSingleton()->GetPosition(); if (auto a = RE::TESForm::LookupByID<RE::Actor>(who)) SendEvent("HB_Test", "foreign_scene", 0, a); });
				Sleep(4.0);
				const bool inScene = UI::inScene;
				const float during = fcv();
				Sleep(8.0);
				check(inScene, "ostim cam: the foreign scene runs (OStim's key)");
				check(during == 0.0f, "ostim cam: OStim's free camera stays off in the foreign scene (" + std::to_string(during) + ")");
				Sleep(5.0);
				// our own scene: free camera on for it - and back off after
				Main([&] { if (auto a = RE::TESForm::LookupByID<RE::Actor>(who)) SendEvent("HB_Prompt", "kiss:a", 0, a); });
				float ours = -1; bool sawScene = false;
				for (int i = 0; i < 40; ++i) { Sleep(1.0); if (UI::inScene) { sawScene = true; ours = fcv(); break; } }
				check(sawScene, "ostim cam: our kiss started");
				check(ours == 1.0f, "ostim cam: free camera on during our own scene (" + std::to_string(ours) + ")");
				for (int i = 0; i < 40 && UI::inScene; ++i) Sleep(1.0);
				Main([&] { SendEvent("HB_Test", "stop_ostim", 0, nullptr); });
				Sleep(5.0);
				const float after = fcv();
				check(after == 0.0f, "ostim cam: your setting back after our scene (" + std::to_string(after) + ")");
				Main([&] { if (fc && old >= 0) fc->value = old; if (sel && oldSel >= 0) sel->value = oldSel; for (auto& [g, v] : asks) g->value = v; });
				spdlog::info("TEST ===== Heartbound self-test end (ostim cam) - {} failed =====", fails);
			}
			if (withScene == 16) {   // (1.4, Nexus) controller: a pick in our menu, then Skyrim's own dialogue with the same person - menus and fighting must come back
				const RE::FormID who = nearest;
				check(who != 0, "menu lock: someone nearby");
				using F = RE::ControlMap::UEFlag;
				auto free3 = [&](const char* what) {
					bool act = false, menus = false, fight = false, dlg = true;
					Main([&] {
						auto cm = RE::ControlMap::GetSingleton();
						act = cm->IsActivateControlsEnabled(); menus = cm->AreControlsEnabled(F::kMainFour); fight = cm->IsFightingControlsEnabled();
						dlg = RE::UI::GetSingleton()->IsMenuOpen(RE::DialogueMenu::MENU_NAME);
					});
					spdlog::info("TEST menu lock {}: activate {} menus {} fighting {} skyrim dialogue {}", what, act, menus, fight, dlg);
					return act && menus && fight && !dlg;
				};
				auto talkVanilla = [&] { Main([&] { if (auto a = RE::TESForm::LookupByID<RE::Actor>(who)) a->ActivateRef(RE::PlayerCharacter::GetSingleton(), 0, nullptr, 0, false); }); };
				auto hideVanilla = [&] { Main([] { if (auto q = RE::UIMessageQueue::GetSingleton()) q->AddMessage(RE::DialogueMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide, nullptr); }); };
				UI::testPadLocks = true;
				check(free3("before"), "menu lock: all free before");
				// 1) the reported way: quick dialogue, "Compliment", the A goes on and opens Skyrim's dialogue 0.15 s later
				Main([&] { if (auto a = RE::TESForm::LookupByID<RE::Actor>(who)) UI::OpenTalk(a); });
				Sleep(2.5);
				Main([] { UI::DebugCommand("act:compliment"); });
				Sleep(0.15);
				talkVanilla();
				Sleep(5.0);
				check(free3("after a pick + slipped A"), "menu lock: menus, fighting, activate free after a pick and Skyrim's dialogue");
				hideVanilla(); Sleep(3.0);
				// 2) Skyrim's dialogue opens while our lock holds, our give-back comes while it is open, then it closes
				Main([] { UI::BlockActivate(true); });
				talkVanilla();
				Sleep(0.3);
				Main([] { UI::BlockActivate(false); });
				Sleep(2.5);
				hideVanilla();
				Sleep(3.0);
				check(free3("after skyrim's dialogue closed"), "menu lock: all free after Skyrim's dialogue that opened during our lock");
				UI::testPadLocks = false;
				Main([] { auto cm = RE::ControlMap::GetSingleton(); for (auto f : { F::kActivate, F::kMainFour, F::kFighting }) if (!cm->AreControlsEnabled(f)) cm->ToggleControls(f, true, false); });
				spdlog::info("TEST ===== Heartbound self-test end (menu lock) - {} failed =====", fails);
			}
			if (withScene == 14) {   // (1.4, Nexus) a date: you wait at the meeting place, she is stuck elsewhere - she is brought over; if she still does not come, it is not your fault
				RE::FormID who = 0; Rel keep{}; bool had = false; RE::FormID door = 0;
				Main([&] {
					auto p = RE::PlayerCharacter::GetSingleton();
					for (auto a : AI::NearbyActors(1500.0f)) if (a != p && !a->IsPlayerTeammate() && IsRomanceable(a)) { who = a->GetFormID(); break; }
					if (auto c = p->GetParentCell()) c->ForEachReference([&](RE::TESObjectREFR* r) {
						if (auto tp = r->extraList.GetByType<RE::ExtraTeleport>(); tp && tp->teleportData && tp->teleportData->linkedDoor.get()) { door = tp->teleportData->linkedDoor.get()->GetFormID(); return RE::BSContainer::ForEachResult::kStop; }
						return RE::BSContainer::ForEachResult::kContinue; });
					std::scoped_lock l(Lock());
					if (auto a = RE::TESForm::LookupByID<RE::Actor>(who)) { if (auto r = FindRel(who)) { keep = *r; had = true; } GetRel(a); }
				});
				check(who != 0 && door != 0, "date: someone who can date, and a door out of here");
				auto setup = [&](bool fetched, bool atSpot, double endIn, bool stuck = false) {
					Main([&] {
						auto p = RE::PlayerCharacter::GetSingleton(); auto a = RE::TESForm::LookupByID<RE::Actor>(who);
						auto d = RE::TESForm::LookupByID<RE::TESObjectREFR>(door);
						if (a && d) a->MoveTo(d);   // she is outside, behind a door - as if she could not find her way
						if (a) a->EnableAI(!stuck);   // stuck for real: she cannot come back by herself
						std::scoped_lock l(Lock());
						g_rdv = {};
						g_rdv.actor = who; g_rdv.type = kRdvOutside; g_rdv.spot = 0x14;   // the meeting place: where you stand
						const auto pp = p->GetPosition();
						g_rdv.x = pp.x + (atSpot ? 0.0f : 50000.0f); g_rdv.y = pp.y; g_rdv.z = pp.z;
						g_rdv.worldOrCell = p->GetParentCell() ? p->GetParentCell()->GetFormID() : 0;
						g_rdv.start = Now() - 0.5 / 24.0; g_rdv.end = Now() + endIn;
						g_rdv.active = true; g_rdv.prepared = true; g_rdv.fetched = fetched;
					});
				};
				auto rel = [&](int& stood) { Main([&] { std::scoped_lock l(Lock()); auto r = FindRel(who); stood = r ? r->stoodUp : -1; }); };
				// 1) she is stuck: you wait - after a quarter of an hour she is brought over and the date begins
				setup(false, true, 2.0 / 24.0);
				bool came = false, fetched = false, met = false;
				for (int i = 0; i < 120 && !met; ++i) { Sleep(1.0); Main([&] { std::scoped_lock l(Lock()); came = g_rdv.playerCame; fetched = g_rdv.fetched; met = g_rdv.met; if (came && !fetched && g_rdv.cameAt > 0) g_rdv.cameAt = Now() - 0.3 / 24.0; }); }
				check(came, "date: you are at the meeting place");
				check(fetched, "date: she was stuck and was brought over");
				check(met, "date: she arrived, the date begins");
				Sleep(4.0);
				Main([&] { SendEvent("HB_Test", "stop_ostim", 0, nullptr); if (auto a = RE::TESForm::LookupByID<RE::Actor>(who)) SendEvent("HB_Initiative", "meet_release", 0, a); std::scoped_lock l(Lock()); g_rdv = {}; AI::SetBusy(false); });
				Sleep(4.0);
				// 2) she still does not come (even after being sent): you were there - no blame
				Main([&] { std::scoped_lock l(Lock()); g_rdv = {}; AI::SetBusy(false); });
				int s0 = 0, s1 = 0; rel(s0);
				setup(true, true, 0.08 / 24.0, true);
				bool met2 = false, over2 = false;
				for (int i = 0; i < 60; ++i) { Sleep(1.0); bool on = true; Main([&] { std::scoped_lock l(Lock()); on = g_rdv.active; met2 = met2 || g_rdv.met; }); if (!on) { over2 = true; break; } }
				check(!met2 && over2, "date: she really could not come, and the date ran out");
				rel(s1);
				check(s1 == s0, "date: she did not come, you waited - not counted as standing her up (" + std::to_string(s0) + " -> " + std::to_string(s1) + ")");
				// 3) you were not there: that is still standing her up
				setup(true, false, 0.08 / 24.0, true);
				for (int i = 0; i < 60; ++i) { Sleep(1.0); bool on = true; Main([&] { std::scoped_lock l(Lock()); on = g_rdv.active; }); if (!on) break; }
				rel(s1);
				check(s1 == s0 + 1, "date: you did not come - she was stood up (" + std::to_string(s0) + " -> " + std::to_string(s1) + ")");
				Main([&] {
					std::scoped_lock l(Lock());
					if (auto r = FindRel(who)) *r = had ? keep : Rel{};   // test copy, never saved
					g_rdv = {}; AI::SetBusy(false);
					if (auto a = RE::TESForm::LookupByID<RE::Actor>(who)) a->EnableAI(true);
				});
				spdlog::info("TEST ===== Heartbound self-test end (date) - {} failed =====", fails);
			}
			if (withScene == 13) {   // (1.5) the partner leads the scene by nature and mood (main game, OStim)
				const RE::FormID who = nearest;
				check(who != 0, "lead: someone nearby");
				const int old = Cfg("sexAuto");
				float use = -1, sel = -1;
				auto dh = RE::TESDataHandler::GetSingleton();
				Main([&] {
					SetCfg("sexAuto", 2);
					std::scoped_lock l(Lock());
					for (auto a : AI::NearbyActors(3000.0f)) {
						if (!FindRel(a->GetFormID())) continue;
						int on = 0; std::string why;
						for (int i = 0; i < 40; ++i) if (AutoLeads(a, &why)) ++on;
						spdlog::info("TEST lead: {} nature {} - takes over {} of 40 ({})", Name(a), GetTraits(a).pers, on, why);
					}
					auto u = dh->LookupForm<RE::TESGlobal>(0xDA6, "OStim.esp");
					auto s = dh->LookupForm<RE::TESGlobal>(0xDA7, "OStim.esp");
					use = u ? u->value : -1; sel = s ? s->value : -1;
					if (s) s->value = 0;   // no furniture question in this test (put back below)
					SendEvent("HB_Test", "stop_ostim", 0, nullptr);
				});
				check(Cfg("sexAuto") == 2, "lead: setting by nature and mood");
				Sleep(6.0);
				Main([&] { if (auto a = RE::TESForm::LookupByID<RE::Actor>(who)) SendEvent("HB_Prompt", "sex:a", 0, a); });
				Sleep(25.0);   // walk over, scene starts, the lead is decided
				Main([&] { SendEvent("HB_Test", "stop_ostim", 0, nullptr); });
				Sleep(6.0);
				Main([&] {
					SetCfg("sexAuto", old);
					if (auto s = dh->LookupForm<RE::TESGlobal>(0xDA7, "OStim.esp"); s && sel >= 0) s->value = sel;
				});
				check(Cfg("sexAuto") == old, "lead: your setting put back (" + std::to_string(old) + ")");
				spdlog::info("TEST lead: done (the scene's lead lines above: DLL 'scene lead:' and Papyrus 'scene lead:')");
				spdlog::info("TEST ===== Heartbound self-test end (lead) - {} failed =====", fails);
			}
			if (withScene == 10 || withScene == 11 || withScene == 12) {   // (1.4) Nexus: sleeping together was no real sleep; another menu took the focus and ours hung
				const RE::FormID who = nearest;
				check(who != 0, "sleep: someone nearby");
				if (withScene != 12) {   // 12: only kiss + OStim (main game)
				auto spells = [] {
					auto p = RE::PlayerCharacter::GetSingleton();
					std::string s;
					for (auto [id, n] : { std::pair{ 0xFB981u, "Rested" }, std::pair{ 0xFB984u, "WellRested" }, std::pair{ 0xCDA1Du, "comfort" } })
						if (auto sp = RE::TESForm::LookupByID<RE::SpellItem>(id); sp && p->HasSpell(sp)) s += std::string(n) + " ";
					return s.empty() ? std::string("none") : s;
				};
				Main([&] { SendEvent("HB_Test", "", 0, RE::TESForm::LookupByID<RE::Actor>(who)); });   // is Papyrus there?
				Sleep(5.0);
				std::string s0, menu;
				float h0 = 0, h1 = 0;
				Main([&] {
					for (auto id : { 0xFB981u, 0xFB984u }) if (auto sp = RE::TESForm::LookupByID<RE::SpellItem>(id)) RE::PlayerCharacter::GetSingleton()->RemoveSpell(sp);   // a fresh start (never saved)
					s0 = spells();
					h0 = RE::Calendar::GetSingleton()->GetHoursPassed();
					if (auto a = RE::TESForm::LookupByID<RE::Actor>(who)) SendEvent("HB_Prompt", "sleep_after:a", 0, a);   // "Fall asleep together" as if answered
				});
				Sleep(4.0);
				Main([&] {
					auto ui = RE::UI::GetSingleton();
					auto m = ui ? ui->GetMenu<RE::SleepWaitMenu>() : nullptr;
					menu = std::format("open {} sleeping {}", ui && ui->IsMenuOpen(RE::SleepWaitMenu::MENU_NAME), m ? m->GetRuntimeData().isSleeping : false);
				});
				spdlog::info("TEST sleep menu: {} | spells before: {}", menu, s0);
				check(menu == "open true sleeping true", "sleep: Skyrim's sleep menu opens in sleep mode (" + menu + ")");
				// the runner presses Enter now (one hour, as a player would), then the game sleeps
				for (int i = 0; i < 60; ++i) {
					Sleep(1.0);
					bool open = true;
					Main([&] { auto ui = RE::UI::GetSingleton(); open = ui && ui->IsMenuOpen(RE::SleepWaitMenu::MENU_NAME); });
					if (!open && i > 2) break;
				}
				Sleep(5.0);
				std::string s1;
				Main([&] { s1 = spells(); h1 = RE::Calendar::GetSingleton()->GetHoursPassed(); });
				spdlog::info("TEST sleep after: slept {:.2f} h | spells after: {}", h1 - h0, s1);
				Main([&] {   // what the player has now (other mods, e.g. Sunhelm, may give their own rest instead of Skyrim's)
					auto p = RE::PlayerCharacter::GetSingleton();
					std::string sp, ef;
					for (auto s : p->GetActorRuntimeData().addedSpells) if (s) sp += std::string(s->GetName()) + "; ";
					if (auto l = p->AsMagicTarget()->GetActiveEffectList()) for (auto e : *l) if (e && e->GetBaseObject()) ef += std::string(e->GetBaseObject()->GetName()) + "; ";
					spdlog::info("TEST sleep player spells: {}", sp);
					spdlog::info("TEST sleep player effects: {}", ef);
				});
				check(h1 - h0 > 0.5f, std::format("sleep: time passed ({:.2f} h)", h1 - h0));
				check(s1.find("Rested") != std::string::npos, "sleep: Skyrim gave Rested / Well Rested - a real sleep (" + s1 + ")");

				}
				if (withScene != 12) {
				const bool magelight = UI::ViewState().find("ui=magelight") != std::string::npos;
				if (magelight) spdlog::info("TEST focus: skipped - Magelight UI reports a lost focus itself (the Prisma watchdog is for Prisma UI)");
				else {
				// another view takes the focus from our menu (like another mod's menu on the same key)
				Main([&] { UI::OpenMain(); });
				Sleep(2.0);
				std::string f0, f1, f2;
				Main([&] { f0 = UI::FocusTest(0); });
				Main([&] { f1 = UI::FocusTest(1); });
				Sleep(2.5);
				Main([&] { f2 = UI::FocusTest(0); UI::FocusTest(2); });
				Sleep(1.5);
				std::string f3;
				Main([&] { f3 = UI::FocusTest(0); });
				spdlog::info("TEST focus: open {} | other view takes it {} | 2.5 s later {} | other closed {}", f0, f1, f2, f3);
				check(f0.starts_with("menu true focus true"), "focus: our menu open and focused (" + f0 + ")");
				check(f2.starts_with("menu false"), "focus: our menu closed itself when another view took the focus (" + f2 + ")");
				check(f3.starts_with("menu false") && f3.find("activate true") != std::string::npos, "focus: everything given back after (" + f3 + ")");
				}
				}
				Main([&] { if (UI::MenuOpen()) UI::CloseMenu(); });
				Sleep(1.0);
				if (withScene == 11 || withScene == 12) {   // main game (Vortex test profile): a kiss with a helmet on, then OStim's furniture choice
					auto dh = RE::TESDataHandler::GetSingleton();
					auto head = [] {
						auto p = RE::PlayerCharacter::GetSingleton();
						auto ar = p->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kHead);
						if (!ar) ar = p->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kHair);
						return ar ? std::string(ar->GetName()) : std::string("nothing");
					};
					std::string h0, h1, h2;
					Main([&] { SendEvent("HB_Test", "stop_ostim", 0, nullptr); });
					Sleep(6.0);
					Main([&] {
						if (auto helm = RE::TESForm::LookupByID<RE::TESObjectARMO>(0x12E4D)) {   // Iron Helmet
							auto p = RE::PlayerCharacter::GetSingleton();
							p->AddObjectToContainer(helm, nullptr, 1, nullptr);
							RE::ActorEquipManager::GetSingleton()->EquipObject(p, helm, nullptr, 1, nullptr, false, true, false, true);
						}
						SendEvent("HB_Test", "helmet", 0, RE::TESForm::LookupByID<RE::Actor>(who));   // Papyrus EquipItem too (player and {him})
					});
					Sleep(3.0);
					for (int i = 0; i < 10 && h0.empty(); ++i) { Sleep(0.5); Main([&] { if (head() != "nothing") h0 = head(); }); }
					spdlog::info("TEST kiss helmet: worn after equip: {}", h0.empty() ? "nothing" : h0);
					Sleep(1.0);
					Main([&] { h0 = head(); if (auto a = RE::TESForm::LookupByID<RE::Actor>(who)) SendEvent("HB_Prompt", "kiss:a", 0, a); });
					Sleep(13.0);   // walk over (about 5 s), then the kiss runs
					Main([&] { h1 = head(); SendEvent("HB_Test", "helmet_check", 0, RE::TESForm::LookupByID<RE::Actor>(who)); });
					Sleep(30.0);
					Main([&] { h2 = head(); SendEvent("HB_Test", "helmet_check", 0, RE::TESForm::LookupByID<RE::Actor>(who)); });
					spdlog::info("TEST kiss helmet: before {} | in the scene {} | after {}", h0, h1, h2);
					check(h0 != "nothing", "kiss: the player wears a helmet before (" + h0 + ")");
					check(h1 == "nothing", "kiss: helmet off during the kiss (" + h1 + ")");
					check(h2 == h0, "kiss: helmet back on after (" + h2 + ")");
					Main([&] { SendEvent("HB_Test", "stop_ostim", 0, nullptr); });
					Sleep(6.0);
					// OStim's furniture selection: on for this run (never saved), Heartbound must let OStim ask
					float use = -1, sel = -1;
					Main([&] {
						auto u = dh->LookupForm<RE::TESGlobal>(0xDA6, "OStim.esp");
						auto s = dh->LookupForm<RE::TESGlobal>(0xDA7, "OStim.esp");
						use = u ? u->value : -1; sel = s ? s->value : -1;
						spdlog::info("TEST ostim furniture: yours use {} select {} - both on for this test", use, sel);
						if (u) u->value = 1; if (s) s->value = 1;
						if (auto a = RE::TESForm::LookupByID<RE::Actor>(who)) SendEvent("HB_Prompt", "sex:a", 0, a);
					});
					Sleep(6.0);
					std::string box;
					Main([&] { auto ui = RE::UI::GetSingleton(); box = "none"; if (ui) for (auto& [name, m] : ui->menuMap) if (m.menu && ui->IsMenuOpen(name) && (name == RE::MessageBoxMenu::MENU_NAME || std::string(name.c_str()).find("List") != std::string::npos || std::string(name.c_str()).find("Wheel") != std::string::npos || std::string(name.c_str()).find("CustomMenu") != std::string::npos)) box = std::string("open (") + name.c_str() + ")"; });
					spdlog::info("TEST ostim furniture box: {}", box);
					check(box.starts_with("open"), "ostim: OStim asks where (message box " + box + ")");
				}
				spdlog::info("TEST ===== Heartbound self-test end (nexus fixes) - {} failed =====", fails);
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
