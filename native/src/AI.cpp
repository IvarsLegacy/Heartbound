// Herzensband - who wants what, and when (runs on the main thread once per second)
#include "HB.h"

#include <chrono>
#include <cmath>
#include <thread>

namespace HB::AI
{
	std::atomic<bool> busy{ false };
	std::atomic<double> busySince{ 0.0 };

	namespace
	{
		std::atomic<bool> pending{ false };
		std::atomic<bool> inGame{ false };   // (1.2.2) nothing is sent to the main thread before the first save / new game has loaded
		double nextPartner = 0, nextAdmirer = 0;
		RE::FormID lastFurniture = 0;
		std::unordered_map<std::string, int> sitDay;
		std::unordered_map<RE::FormID, int> sentRank;
		std::unordered_map<RE::FormID, double> flowerAt;   // each situation once a day
		std::unordered_map<RE::FormID, double> realCooldown;
		std::string lastGuide;

		double RealNow()
		{
			using namespace std::chrono;
			return duration<double>(steady_clock::now().time_since_epoch()).count();
		}

		RE::PlayerCharacter* P() { return RE::PlayerCharacter::GetSingleton(); }

		bool InDialogueWith(RE::Actor* a)
		{
			auto mtm = RE::MenuTopicManager::GetSingleton();
			if (!mtm) return false;
			auto sp = mtm->speaker.get();
			return sp && sp.get() == a;
		}

		bool ActorFree(RE::Actor* a, bool seatedOk = false)
		{
			if (!a || !a->Is3DLoaded() || a->IsDead() || a->IsInCombat() || a->IsInKillMove()) return false;
			if (a->IsHostileToActor(P()) || a->IsAngryWithPlayer()) return false;
			auto st = a->AsActorState();
			if (!st) return false;
			if (const auto ss = st->GetSitSleepState(); ss != RE::SIT_SLEEP_STATE::kNormal && !(seatedOk && ss == RE::SIT_SLEEP_STATE::kIsSitting)) return false;
			if (st->IsBleedingOut() || st->IsSwimming() || a->IsOnMount()) return false;
			if (InDialogueWith(a)) return false;
			if (a->GetCurrentScene()) return false;   // (1.2) busy in a quest scene: never pull her out of it
			return true;
		}

		bool MenusClear()
		{
			auto ui = RE::UI::GetSingleton();
			if (!ui || ui->GameIsPaused()) return false;
			// (1.2) quest conversations often go on line after line: keep still for a while after every dialogue
			static auto lastTalk = std::chrono::steady_clock::time_point{};
			const auto tnow = std::chrono::steady_clock::now();
			if (ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME)) lastTalk = tnow;
			if (lastTalk.time_since_epoch().count() && tnow - lastTalk < std::chrono::seconds(20)) return false;
			for (auto m : { RE::DialogueMenu::MENU_NAME, RE::LoadingMenu::MENU_NAME, RE::MainMenu::MENU_NAME, RE::Console::MENU_NAME,
					 RE::BarterMenu::MENU_NAME, RE::ContainerMenu::MENU_NAME, RE::GiftMenu::MENU_NAME, RE::FavoritesMenu::MENU_NAME,
					 RE::SleepWaitMenu::MENU_NAME, RE::LockpickingMenu::MENU_NAME, RE::BookMenu::MENU_NAME })
				if (ui->IsMenuOpen(m)) return false;
			if (OverlayOpen()) return false;   // (1.2) OAR's editor and other overlay windows
			return !UI::MenuOpen() && !UI::PromptOpen();
		}

		bool PlayerFree(bool allowFurniture)
		{
			auto p = P();
			if (!p || p->IsDead() || p->IsInCombat() || p->IsInKillMove()) return false;
			auto st = p->AsActorState();
			if (!st) return false;
			if (!allowFurniture && st->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal) return false;
			if (st->IsSwimming() || st->IsBleedingOut()) return false;
			if (Cfg("blockMounted") && p->IsOnMount()) return false;
			if (Cfg("blockWeapon") && st->IsWeaponDrawn()) return false;
			if (Cfg("blockSneak") && p->IsSneaking()) return false;
			// (1.2) the player is part of a quest scene, or a quest has taken the controls (cutscene, credits, teleport)
			if (p->GetCurrentScene()) return false;
			if (auto cm = RE::ControlMap::GetSingleton(); cm && (!cm->IsMovementControlsEnabled() || !cm->IsActivateControlsEnabled())) return false;
			return MenusClear();
		}

		float Dist(RE::Actor* a) { return a->GetPosition().GetDistance(P()->GetPosition()); }

		void Fire(const char* action, RE::Actor* a, float num = 0);
	}

	// (1.2.7) SkyrimNet: the AI chose an action for {him} (kiss, hug, date_invite). It goes through Heartbound like {his}
	// own initiative - the same conditions, then {his} question to you. fire = false only checks.
	bool SkyrimNetAction(RE::Actor* a, const std::string& act, bool fire)
	{
		// why not - in the log, once in a while per person (SkyrimNet asks often)
		auto no = [&](const char* why) {
			static std::unordered_map<RE::FormID, double> last;
			if (a && RealNow() - last[a->GetFormID()] > 20.0) { last[a->GetFormID()] = RealNow(); spdlog::info("skyrimnet: {} '{}' not now - {}", Name(a), act, why); }
			return false;
		};
		if (!a || HBOff() || !Cfg("skyrimnet") || !Cfg("skyrimnetActions")) return false;
		if (act != "kiss" && act != "hug" && act != "date_invite") return false;
		if (busy) return no("Heartbound busy");
		std::scoped_lock l(Lock());
		Rel* r = FindRel(a->GetFormID());
		if (!r) return no("unknown");
		if (!r->initAllowed || r->heartbroken || r->movedOn || r->friendMode) return no("not allowed for this person");
		if (!ActorFree(a)) return no("busy (scene, sitting, combat, dialogue)");
		if (!PlayerFree(false)) return no("player not free");
		if (auto it = realCooldown.find(a->GetFormID()); it != realCooldown.end() && it->second > RealNow()) return no("asked a moment ago");
		// (1.2.9) Nexus: with SkyrimNet relationships grew too fast - the AI asked every few real minutes. Now no more
		// often than {he} would come to you on {his} own (at least two game hours since {his} last request)
		if (Now() - r->lastInit < 2.0 / 24.0) return no("asked you less than two game hours ago");
		const bool interested = InterestAllowed(a);
		bool ok = false;
		if (act == "hug") ok = r->stage >= kFriend;
		else if (act == "kiss") ok = interested && r->stage >= Cfg("minStageKiss");
		else ok = Cfg("affairs") && interested && r->stage >= kSmitten && !g_rdv.active && Now() >= r->blockedUntil;
		if (!ok) return no("stage or interest too low");
		if (!fire) return true;
		r->lastInit = Now();
		spdlog::info("skyrimnet: {} chose '{}' - through Heartbound", Name(a), act);
		Fire(act.c_str(), a);
		return true;
	}

	namespace
	{
		void Fire(const char* action, RE::Actor* a, float num)
		{
			SetBusy(true);
			realCooldown[a->GetFormID()] = RealNow() + 150.0;
			spdlog::info("initiative {} -> {}", Name(a), action);
			if (Rel* cr = FindRel(a->GetFormID()); cr && GetTraits(a).pers == kClingy && std::string_view(action) != "cling_nerve") cr->clingAsks++;
			if (Rel* lr = FindRel(a->GetFormID()); lr && std::string_view(action) == "love_say") lr->lastLoveSay = Now();
			if (Rel* gr = FindRel(a->GetFormID()); gr && std::string_view(action) == "guilt_trip") gr->lastGuilt = Now();
			if (std::string_view(action).starts_with("sit_")) sitDay[action] = static_cast<int>(Now());
			SendEvent("HB_Initiative", action, num, a);
		}

		double FreqSeconds()
		{
			switch (Cfg("initFreq")) {
			case 1: return 540;
			case 3: return 130;
			case 4: return 70;
			default: return 270;
			}
		}

		bool PartnerInitiative()
		{
			const double now = Now();
			const float hour = Hour();
			const bool night = hour >= 20.0f || hour < 5.0f;
			auto cell = P()->GetParentCell();
			const bool interior = cell && cell->IsInteriorCell();
			struct Cand { RE::Actor* a; const char* act; float w; };
			std::vector<Cand> c;
			const bool interestPlayerAroused = OslArousal(RE::PlayerCharacter::GetSingleton()) >= 70.0f;   // (1.2.7) OSL Aroused
			for (auto a : NearbyActors(1900.0f)) {
				Rel* r = FindRel(a->GetFormID());
				if (!r || !r->initAllowed || !ActorFree(a)) continue;
				if (AgBusy(a)) continue;   // (1.2.7) OStim Afterglow sends {him} to you or {he} has something to say: Afterglow first
				const float des = FeltDesire(a, *r);   // (1.2.7) with OSL Aroused: desire coloured by arousal
				if (auto it = realCooldown.find(a->GetFormID()); it != realCooldown.end() && it->second > RealNow()) continue;
				// urgent ones first
				if (r->neglected && r->stage >= kPartner) { r->reunionPending = false; Fire("neglect", a); return true; }
				// (1.1) a friend comes back to "more than a friend" - face to face
				if (r->friendMode && r->fMore == 1 && FriendMoreAnswer(a, *r)) { r->lastInit = now; realCooldown[a->GetFormID()] = RealNow() + 150.0; return true; }
				if (r->reunionPending && r->stage >= kPartner) { Fire("reunion", a); return true; }
				if (r->confrontPending && r->jeal >= 55) { Fire("confront", a); return true; }
				// life together: an anniversary today, a forgotten one, a wish that was missed - she says it now
				if (r->stage >= kPartner && r->partnerSince > -1e8) {
					const int months = static_cast<int>((now - r->partnerSince) / 30.0);
					if (((months >= 1 && months > r->annivDone) || r->annivForgot || r->wishMissed) && BondMoment(a, *r)) {
						r->lastInit = now; realCooldown[a->GetFormID()] = RealNow() + 150.0; return true;
					}
				}
				// (1.2.5) Fertility Mode: news about your child - {he} comes over to tell you
				if (r->babyNews && BondMoment(a, *r)) { r->lastInit = now; realCooldown[a->GetFormID()] = RealNow() + 150.0; return true; }
				if (r->heartbroken && r->stage < kPartner) continue;
				// (1.1) someone who has come to like you asks by {himself}: "friends?" - only if {he} isn't hoping for more
				if (!r->friendMode && r->stage < kPartner && !r->affair && !r->secret && r->fBond >= 35.0f && r->aff >= 30.0f && r->fear < 15.0f &&
					now - r->fLastAsk > 3.0 && now - r->lastInit > 0.5 && !(r->stage == kSmitten && InterestAllowed(a)) && !Spouse(a) &&
					(r->fDeclinedBond < 0.0f || r->fBond >= r->fDeclinedBond + 15.0f))   // you said no: only once you've grown closer since
					c.push_back({ a, "fr_npc_offer", 1.5f + r->fBond / 40.0f });
				const bool leads = TakesLead(a);   // (1.1) Commanding: does not wait for you
				const bool clingy = GetTraits(a).pers == kClingy;
				// (1.1) Clingy: after ten times coming to you, {he} asks whether {he} gets on your nerves
				if (clingy && r->clingAsks >= 10 && now >= r->clingQuietUntil && ((r->stage >= kSmitten && !r->secret) || r->friendMode)) { r->clingAsks = 0; Fire("cling_nerve", a); return true; }
				if (clingy && now < r->clingQuietUntil && Rand01() < 0.7f) continue;   // you said "a little": {he} holds back
				const int mine = GetTraits(a).pers;
				if (now - r->lastInit < ((mine == kInfatuated || clingy) ? 0.7 : mine == kAloof ? 4.0 : leads ? 1.0 : 1.5) / 24.0) continue;   // (1.1) Aloof: rarely comes to you
				// a secret crush: little signs, then one day the confession
				if (r->secret && r->stage == kSmitten) {
					const float sb = 0.5f + des / 80.0f;
					c.push_back({ a, "touch", 2.5f * sb });
					c.push_back({ a, "smile", 1.5f * sb });
					// the shy ones never say it: a rose appears in your pack (at most every two days)
					if (GetTraits(a).pers == kShy && now - flowerAt[a->GetFormID()] > 2.0) c.push_back({ a, "flower", 1.2f * sb });
					if (des >= 55 && r->aff >= 55 && now >= r->blockedUntil && now - r->lastConfess > 3.0 && r->together >= 6.0f)
						c.push_back({ a, "confess", (2.0f + (r->jeal >= 30 ? 2.0f : 0.0f)) * sb });
					continue;
				}
				if (r->stage < Cfg("initMinStage") && !r->friendMode) continue;   // (1.1) friends you agreed on come to you anyway
				{
					// her husband is close by: just a secret glance, nothing more
					RE::Actor* sn = nullptr;
					if (Spouse(a, &sn) && sn) { c.push_back({ a, "smile", 1.0f }); continue; }
				}
				float base = (0.5f + (r->aff + des) / 120.0f) * (leads ? 1.4f : 1.0f);
				// (1.2.7) Afterglow: a devoted partner (hearts 3..5) seeks you out a little more; OSL: you are visibly aroused
				if (const int hearts = AgHearts(a); hearts >= 3) base *= 1.0f + (hearts - 2) * 0.1f;
				if (r->stage >= kPartner && interestPlayerAroused) base *= 1.25f;
				const bool interested = InterestAllowed(a);
				// situations: the place and the moment make the request
				{
					const int today = static_cast<int>(now);
					auto fresh = [&](const char* k) { auto it = sitDay.find(k); return it == sitDay.end() || it->second != today; };
					auto use = [&](const char* k, float w) { if (fresh(k)) c.push_back({ a, k, w * base }); };
					const bool close = r->stage >= kSmitten || r->affair;
					auto sky = RE::Sky::GetSingleton();
					auto w = sky ? sky->currentWeather : nullptr;
					const bool wet = w && (w->data.flags.any(RE::TESWeather::WeatherDataFlag::kRainy) || w->data.flags.any(RE::TESWeather::WeatherDataFlag::kSnow));
					const bool clear = w && w->data.flags.any(RE::TESWeather::WeatherDataFlag::kPleasant);
					if (!interior && wet && r->stage >= kFriend) use("sit_rain", 6.0f);
					if (!interior && clear && close && interested && hour >= 18.0f && hour < 20.5f) use("sit_sunset", 7.0f);
					if (InInn() && night && close && interested && des >= 45 && Cfg("initSex")) use("sit_room", 6.0f);
					if (Cfg("drunk") && InInn() && r->stage >= kFriend && hour >= 16.0f) use("sit_drink", 5.0f);   // she buys you a drink
					if (r->stage >= kPartner && StressLevel() >= 65.0f) use("sit_comfort", 9.0f);  // you look worn out: she comes to hold you
					if (cell && cell->GetFormID() == 0x16BD7 && r->stage == kPartner) use("sit_mara", 12.0f);
				}
				// (1.1) friends: an honest word about your love life, a wingman's hint - and with the best friend, more if you both agreed
				if (r->friendMode) {
					if (now - r->fLastAdvice > 1.0 && InReach(a, 300.0f) && !FriendAdvice(a, true).empty()) c.push_back({ a, "fr_advice", 3.0f * base });
					// rarely: the best friend asks whether you'd like to - you may say yes (and stay friends) or keep it as it is
					if (!r->fwb && r->fLevel >= 3 && Cfg("initSex") && r->initSexAllowed && (interior || night) && now - r->fLastAsk > 7.0 && OrientationFits(a))
						c.push_back({ a, "fr_plus_ask", 0.35f * base * (GetTraits(a).libido / 50.0f) });
					if (r->fwb && Cfg("initSex") && r->initSexAllowed && (interior || night) && now - r->lastIntimate > 1.5 && now - r->lastRejected > 1.0)
						c.push_back({ a, "sex", 1.2f * base * (night ? 1.6f : 1.0f) });
				}
				// (1.1) Clingy: "do you still love me?" - often
				if (clingy && ((r->stage >= kSmitten && !r->secret) || r->friendMode)) c.push_back({ a, "cling_ask", 3.5f * base });
				// (1.1) a partner just comes to say it - "I love you" - nothing to choose, one button
				if (r->stage >= kPartner && !r->friendMode && !r->heartbroken && r->aff >= 50.0f && now - r->lastLoveSay > (mine == kAloof ? 6.0 : 1.0)) {
					const float lw = mine == kRomantic || mine == kDevoted || mine == kClingy ? 2.0f : mine == kAloof ? 0.4f : mine == kDomineering ? 0.3f : 1.0f;
					c.push_back({ a, "love_say", lw * base });
				}
				// (1.1) Guilt: you said no, missed a wish, hurt {him}, or {he} is unhappy - "No, it's fine… I'm not important anyway."
				if (mine == kGuilt && r->stage >= kSmitten && !r->secret && !r->friendMode && now - r->lastGuilt > 1.0 &&
					(now - r->lastDeclined < 1.0 || r->wishMissed || now - r->lastHurt < 2.0 || (r->stage >= kPartner && r->content < 40.0f)))
					c.push_back({ a, "guilt_trip", (3.0f + std::min(r->guiltWins, 6) * 0.5f) * base });
				const bool demands = GetTraits(a).pers == kDomineering;   // (1.1) she does not court you - she expects
				c.push_back({ a, "smile", (demands ? 0.6f : 2.0f) * base });
				if (demands && r->stage >= kSmitten && now - r->lastClaim > 0.5 && now - r->lastRejected > 0.5) c.push_back({ a, "summon", 2.5f * base });
				if (r->stage >= kPartner && !r->heartbroken) c.push_back({ a, "life", 3.0f * base });   // everyday words, wishes
				if (r->stage >= kFriend && !demands) c.push_back({ a, "hug", 3.0f * base });
				if ((r->stage >= kSmitten || r->affair) && !demands) {
					const int pers = GetTraits(a).pers;
					c.push_back({ a, "hands", 1.6f * base * (pers == kShy ? 2.0f : pers == kClingy ? 2.4f : pers == kRomantic ? 1.4f : 1.0f) });   // (1.1) Clingy: "may I hold your hand?"
					c.push_back({ a, "embrace", 1.8f * base * (pers == kDevoted || pers == kRomantic ? 1.6f : 1.0f) });
					if (r->stage >= kPartner && pers != kProud && pers != kShy && !leads && UI::FreeRoom(a) >= 90.0f)   // no room: she doesn't ask
						c.push_back({ a, "carry", 0.9f * base * (pers == kPlayful || pers == kBold ? 1.6f : 1.0f) });
					if (pers == kShy && now - flowerAt[a->GetFormID()] > 2.0) c.push_back({ a, "flower", 1.0f * base });
				}
				if (interested && r->stage >= Cfg("minStageKiss")) c.push_back({ a, "kiss", (3.0f + des / 25.0f) * base * (leads ? 1.5f : 1.0f) });
				// (1.1) the ones who lead make it official themselves - they ask you to be theirs, and later for your hand
				if (leads && interested && !r->affair && now - r->lastClaim > 3.0 && now - r->lastRejected > 1.0) {
					if (r->stage == kSmitten && r->aff >= 55) c.push_back({ a, "claim", 2.0f * base });
					else if (r->stage == kPartner && r->aff >= 75 && r->trust >= 50 && now - r->lastPropose > 3.0) c.push_back({ a, "npc_propose", 1.5f * base });
				}

				if (Cfg("initGifts") && r->stage >= kPartner && now - r->lastNpcGift > (demands ? 6.0 : 1.5)) c.push_back({ a, "gift", 1.2f * base });
				if (Cfg("initSex") && r->initSexAllowed && interested && r->stage >= Cfg("minStageSex") && des >= 55)
					c.push_back({ a, "sex", (des - 45.0f) / 12.0f * (night ? 2.0f : 0.7f) * (interior ? 1.4f : 1.0f) * base });
				{
					// the bold ones do not ask with words: she undresses in front of you and waits
					const int pers = GetTraits(a).pers;
					const bool forward = pers == kBold || pers == kPassionate || pers == kPlayful || pers == kCommanding || pers == kDomineering;
					if (forward && Cfg("initSex") && r->initSexAllowed && interested && des >= 60 && r->stage >= kSmitten && (interior || night) && now - r->lastRejected > 1.0)
						c.push_back({ a, "strip", (des - 50.0f) / 20.0f * (pers == kBold ? 1.5f : 0.7f) * (night ? 1.6f : 1.0f) * base });
				}
				if (Cfg("affairs") && interested && r->stage >= kSmitten && !g_rdv.active && now >= r->blockedUntil && hour >= 11 && hour < 19 && now - r->lastRejected > 1.0)
					c.push_back({ a, "date_invite", 0.5f * base * (leads ? 3.0f : 1.0f) });
			}
			if (c.empty()) return false;
			for (auto& x : c) x.w *= GetLegendeMod(x.a).initiative;   // reputation (Legende): some seek you out more, some less
			float sum = 0;
			for (auto& x : c) sum += x.w;
			float roll = Rand01() * sum;
			for (auto& x : c) {
				roll -= x.w;
				if (roll > 0) continue;
				if (std::string_view(x.act) == "touch") {
					Rel& r = GetRel(x.a);
					r.lastInit = now;
					realCooldown[x.a->GetFormID()] = RealNow() + 150.0;
					static const std::vector<const char*> pool = {
						"{n} brushes {his} hand along your back as {he} passes.", "{n} fixes the collar of your armor - a little too carefully.",
						"{n} stands a little closer to you than needed.", "{n}'s fingers touch yours for a moment. Neither of you says a word.",
						"{n} laughs at your joke - longer than it deserved.", "{n} hums quietly to {himself} while watching you." };
					Narrate(Pick(pool), x.a, 1);
					Face(x.a, "blush", 5);
					SendEvent("HB_Initiative", "touch", 0, x.a);
					return true;
				}
				if (std::string_view(x.act) == "flower") {
					Rel& r = GetRel(x.a);
					r.lastInit = now;
					flowerAt[x.a->GetFormID()] = now;
					realCooldown[x.a->GetFormID()] = RealNow() + 150.0;
					static const std::vector<const char*> pool = {
						"You find a red rose tucked into your pack. When you look up, {n} quickly looks away.",
						"A red rose lies on your pack. {n} is suddenly very busy with something else.",
						"Someone left you a red rose. {n}'s cheeks are the same color." };
					Narrate(Pick(pool), x.a, 1);
					Face(x.a, "blush", 6);
					AddSpark(x.a, r, 0.5f);
					SendEvent("HB_Initiative", "flower", 0, x.a);
					return true;
				}
				if (std::string_view(x.act) == "fr_advice") {
					Rel& r = GetRel(x.a);
					r.lastInit = now;
					realCooldown[x.a->GetFormID()] = RealNow() + 150.0;
					return !FriendAdvice(x.a, false).empty();
				}
				if (std::string_view(x.act) == "life") {
					Rel& r = GetRel(x.a);
					if (!BondMoment(x.a, r)) return false;
					r.lastInit = now;
					realCooldown[x.a->GetFormID()] = RealNow() + 150.0;
					return true;
				}
				if (std::string_view(x.act) == "smile") {
					// a look across the room - no walking, no prompt
					Rel& r = GetRel(x.a);
					r.lastInit = now;
					realCooldown[x.a->GetFormID()] = RealNow() + 120.0;
					static const std::vector<const char*> pool = {
						"{n} gives you a loving smile.", "{n} glances over at you and blushes a little.", "{n} winks at you.",
						"You catch {n} gazing at you." };
					static const std::vector<const char*> friendly = {   // (1.1) a friend's look: warm, not in love
						"{n} grins at you from across the room.", "{n} raises a hand and nods to you.", "{n} catches your eye and laughs.",
						"{n} gives you a friendly nod." };
					Narrate(Pick(r.friendMode ? friendly : pool), x.a, r.friendMode ? 6 : 1);
					Face(x.a, r.friendMode ? "smile" : "love", 5);
					SendEvent("HB_Initiative", "glance", 0, x.a);
					return true;
				}
				Fire(x.act, x.a);
				return true;
			}
			return false;
		}

		double fearNoted = -99.0;

		bool Admirers()
		{
			const double now = Now();
			const float hour = Hour();
			std::vector<RE::Actor*> c;
			const float minA = static_cast<float>(Cfg("admirerMin"));
			for (auto a : NearbyActors(1500.0f)) {
				if (!ActorFree(a) || a->IsPlayerTeammate()) continue;
				Rel* r = FindRel(a->GetFormID());
				if (r && (r->movedOn || r->heartbroken || r->stage >= kSmitten || now - r->lastAdmire < 1.0 || now < r->blockedUntil || now - r->lastRejected < 2.0)) continue;
				if (auto it = realCooldown.find(a->GetFormID()); it != realCooldown.end() && it->second > RealNow()) continue;
				// the shy and the gentle keep their distance from someone who looks this dangerous
				if (r == nullptr || r->stage < kAcquaint) {
					const float m = Menace();
					if (m >= 35.0f && MenaceTaste(GetTraits(a).pers) < -0.1f) {
						if (Rand01() < 0.15f && now - fearNoted > 0.1) {
							fearNoted = now;
							static const std::vector<const char*> pool = { "{n} quickly steps out of your way.", "{n} eyes you warily and keeps {his} distance.", "{n} flinches as you pass." };
							Narrate(Pick(pool), a, 0);
							Face(a, "puzzled", 4);
						}
						continue;
					}
				}
				if (Attraction(a) < minA + Rand01() * 15.0f) continue;
				if (Rand01() > GetLegendeMod(a).initiative) continue;   // a bad reputation (Legende) keeps some admirers away
				c.push_back(a);
			}
			if (c.empty()) return false;
			auto a = c[static_cast<size_t>(Rand01() * c.size()) % c.size()];
			const float attr = Attraction(a);
			const auto t = GetTraits(a);
			Rel& r = GetRel(a);
			r.lastAdmire = now;
			// a stranger only speaks up after seeing you on several occasions, over more than a day - and never while you are half naked
			if (now - r.lastSighting > 0.2) { ++r.sightings; r.lastSighting = now; }
			const bool knows = r.sightings >= 3 && now - r.firstMet >= 1.0;
			const bool dressed = P()->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody) != nullptr;
			const float roll = Rand01();
			const bool evening = hour >= 17.0f || hour < 2.0f;
			spdlog::info("admirer {}: attraction {:.0f}, seen {} times, known {:.1f} days, dressed {}", Name(a), attr, r.sightings, now - r.firstMet, dressed);
			if (!dressed) {
				realCooldown[a->GetFormID()] = RealNow() + 300.0;
				static const std::vector<const char*> pool = { "{n} stares at you, then hastily looks elsewhere.", "{n} raises an eyebrow at your lack of clothes.", "{n} blushes and turns away." };
				Narrate(Pick(pool), a, 0);
				Face(a, "puzzled", 4);
				return true;
			}
			if (knows && Cfg("affairs") && !g_rdv.active && attr >= 70 && t.libido >= 55 && evening && roll < 0.18f) {
				Fire("proposition", a);
			} else if (knows && !r.admirerDone && roll < 0.55f) {
				Fire("admire_approach", a);
			} else {
				realCooldown[a->GetFormID()] = RealNow() + 300.0;
				static const std::vector<const char*> pool = {
					"{n} gives you a long, lingering look.", "{n} smiles at you, then quickly looks away.",
					"You notice {n} watching you go.", "{n} shyly brushes back {his} hair as {he} sees you." };
				Narrate(Pick(pool), a, 0);
				Face(a, t.pers == kShy ? "blush" : "smile", 5);
				SendEvent("HB_Initiative", "glance", 0, a);
				r.desire = std::min(100.0f, r.desire + 2.0f);
			}
			return true;
		}
	}

	namespace
	{
		double lastTogether = -1.0;
		bool wasInCombat = false;
		float minHealth = 1.0f;
		std::vector<RE::FormID> combatMates;
	}

	// companions grow closer by spending time together and by surviving danger side by side
	void TogetherAndDanger(double now)
	{
		auto p = P();
		const double dtHours = lastTogether < 0 ? 0.0 : std::clamp((now - lastTogether) * 24.0, 0.0, 2.0);
		lastTogether = now;
		if (dtHours > 0) {
			for (auto a : NearbyActors(2500.0f)) {
				if (!a->IsPlayerTeammate()) continue;
				Rel& r = GetRel(a);
				const float h = static_cast<float>(dtHours);
				r.together += h;
				AddSpark(a, r, h * 0.05f);
				r.aff = std::min(100.0f, r.aff + h * 0.35f * (1.0f - r.aff / 130.0f));
				r.trust = std::min(100.0f, r.trust + h * 0.15f);
				if (InterestAllowed(a) && r.aff >= 35 && !r.heartbroken && !r.movedOn && !r.friendzoned)
					r.desire = std::min(100.0f, r.desire + h * 0.25f * (0.5f + GetTraits(a).libido / 100.0f));
				UpdateStage(a, r);
			}
		}
		const bool combat = p->IsInCombat();
		auto av = p->AsActorValueOwner();
		const float hp = av ? av->GetActorValue(RE::ActorValue::kHealth) / std::max(1.0f, av->GetPermanentActorValue(RE::ActorValue::kHealth)) : 1.0f;
		if (combat) {
			if (!wasInCombat) { minHealth = 1.0f; combatMates.clear(); }
			minHealth = std::min(minHealth, hp);
			for (auto a : NearbyActors(2500.0f))
				if (a->IsPlayerTeammate() && a->IsInCombat() && std::ranges::find(combatMates, a->GetFormID()) == combatMates.end()) combatMates.push_back(a->GetFormID());
		} else if (wasInCombat) {
			for (auto id : combatMates)
				if (Rel* r = FindRel(id)) { r->trust = std::min(100.0f, r->trust + 2.0f); r->aff = std::min(100.0f, r->aff + 1.0f); if (auto ca = RE::TESForm::LookupByID<RE::Actor>(id)) AddSpark(ca, *r, 1.0f); }
			// (1.4) Nexus: a follower with initiative switched off still came running and hugged you after a hard fight -
			// this worried hug is initiative too: the switch in Settings and on {his} page both count
			if (minHealth < 0.35f && !busy && Cfg("initiative") && !Cfg("paused")) {
				RE::Actor* best = nullptr;
				float bestAff = 39.0f;
				for (auto a : NearbyActors(2500.0f)) {
					Rel* r = FindRel(a->GetFormID());
					if (!r || !r->initAllowed || r->heartbroken || now - r->lastWorry < 0.5 || r->aff <= bestAff || !ActorFree(a)) continue;
					best = a; bestAff = r->aff;
				}
				if (best) { GetRel(best).lastWorry = now; Fire("worry", best); }
			}
		}
		wasInCombat = combat;

		// partners notice when you have not washed in a long time (or when you come back from a bath)
		static double lastDirtNote = -99.0;
		static int lastTier = -1;
		const int tier = DirtTier(p);
		if (!combat && !busy && now - lastDirtNote > 0.6 && (tier >= 3 || (tier == 0 && lastTier >= 3))) {
			for (auto a : NearbyActors(900.0f)) {
				Rel* r = FindRel(a->GetFormID());
				if (!r || r->stage < kSmitten || !ActorFree(a)) continue;
				lastDirtNote = now;
				if (tier == 0) {
					static const std::vector<const char*> fresh = { "{n} leans in and breathes you in. \"Now THAT is how you should smell.\"",
						"{n} runs a hand through your clean hair and smiles." };
					Narrate(Pick(fresh), a, 1);
					Face(a, "love", 5);
					r->desire = std::min(100.0f, r->desire + 3.0f);
				} else {
					static const std::vector<const char*> dirty = { "{n} wrinkles {his} nose. \"Gods, when did you last see a bath?\"",
						"{n} keeps a little distance. \"Wash first. Then we'll talk.\"",
						"{n} picks something out of your hair. \"Is that... no. Don't tell me.\"" };
					Narrate(Pick(dirty), a, 2);
					Face(a, "disgust", 4);
				}
				break;
			}
		}
		lastTier = tier;
	}

	void SetBusy(bool b)
	{
		busy = b;
		busySince = RealNow();
		// Heartbound is done with whoever it held: give her back to her own AI (Papyrus still keeps her during a scene)
		if (!b && !UI::inScene && !UI::PromptOpen())
			if (const auto hid = g_holdId.load())
				if (auto h = RE::TESForm::LookupByID<RE::Actor>(hid)) SendEvent("HB_Initiative", "hold_done", 0.0f, h);
	}

	namespace
	{
		// one look around per pass: every NearbyActors() inside the tick filters this list instead of walking all loaded actors again
		struct Seen { RE::Actor* a; float d; };
		std::vector<Seen> g_snap;
		bool g_snapOn = false;
		std::thread::id g_snapThread;
		constexpr float kSnapRadius = 4000.0f;

		void ScanActors(std::vector<Seen>& out, float radius)
		{
			out.clear();
			auto pl = RE::ProcessLists::GetSingleton();
			auto p = P();
			if (!pl || !p) return;
			const auto pp = p->GetPosition();
			for (auto& h : pl->highActorHandles) {
				auto ap = h.get();
				auto a = ap.get();
				if (!a || !a->Is3DLoaded()) continue;
				const float d = a->GetPosition().GetDistance(pp);
				if (d > radius || !IsRomanceable(a)) continue;   // distance first: it is the cheap test
				out.push_back({ a, d });
			}
		}

		struct Snapshot
		{
			Snapshot() { ScanActors(g_snap, kSnapRadius); g_snapThread = std::this_thread::get_id(); g_snapOn = true; }
			~Snapshot() { g_snapOn = false; g_snap.clear(); }
		};
	}

	std::vector<RE::Actor*> NearbyActors(float radius)
	{
		std::vector<RE::Actor*> out;
		if (g_snapOn && radius <= kSnapRadius && std::this_thread::get_id() == g_snapThread) {
			for (auto& x : g_snap)
				if (x.d <= radius) out.push_back(x.a);
			return out;
		}
		std::vector<Seen> tmp;
		ScanActors(tmp, radius);
		out.reserve(tmp.size());
		for (auto& x : tmp) out.push_back(x.a);
		return out;
	}

	std::vector<RE::Actor*> BedPartners()
	{
		std::vector<RE::Actor*> out;
		const int minStage = Cfg("bedMinStage");
		for (auto a : NearbyActors(3500.0f)) {
			Rel* r = FindRel(a->GetFormID());
			if (!r || !(r->stage >= minStage || r->affair) || !ActorFree(a)) continue;
			if (a->GetParentCell() != P()->GetParentCell() && P()->GetParentCell() && P()->GetParentCell()->IsInteriorCell()) continue;
			out.push_back(a);
		}
		std::ranges::sort(out, [](RE::Actor* x, RE::Actor* y) { return FindRel(x->GetFormID())->aff > FindRel(y->GetFormID())->aff; });
		return out;
	}

	// Fable: walk past people and they react to how you look - a heart if they like what they see,
	// a frown if you put them off, a shiver if you frighten them. Once in a while per person, never in a crowd of symbols.
	void PassBy(RE::PlayerCharacter* p)
	{
		if (!p || !Cfg("emotes") || busy) return;
		if (!PlayerFree(true)) return;   // (1.2) not in a quest scene, cutscene or right after a conversation
		auto ui = RE::UI::GetSingleton();
		if (!ui || ui->GameIsPaused()) return;
		static std::unordered_map<RE::FormID, double> seen;   // real seconds
		static double lastAny = 0;
		const double t = RealNow();
		if (t - lastAny < 2.5) return;
		for (auto a : NearbyActors(260.0f)) {
			if (!a || a->IsDead() || a->IsInCombat() || !a->Is3DLoaded() || !IsRomanceable(a) || a->IsPlayerTeammate()) continue;
			if (a->GetPosition().GetDistance(p->GetPosition()) > 230.0f) continue;
			double& last = seen[a->GetFormID()];
			if (t - last < 240.0) continue;
			last = t;
			const Rel* r = FindRel(a->GetFormID());
			if (r && r->stage >= kPartner) continue;   // your partner shows it in other ways
			const float fear = MenaceEffect(a, r);
			const float style = StyleEffect(a, r);
			const float skin = RevealEffect(a, r);   // (1.2.5)
			const float att = Attraction(a);
			const char* sym = nullptr;
			if (fear <= -5.0f || (r && r->fear >= 20.0f)) sym = "fear";
			else if (att >= 72.0f) sym = "hearts";
			else if (att >= 58.0f) sym = "heart";
			else if (FriendlyOnly(a) && Likeability(a) >= 62.0f) sym = "fheart";   // (1.1) not drawn to you that way - but likes you: a blue heart
			else if (style <= -4.0f || skin <= -5.0f || (InterestAllowed(a) && att <= 12.0f)) sym = "disgust";   // she really dislikes what she sees
			if (!sym || (std::rand() % 100) >= 70) continue;
			spdlog::info("pass-by: {} {} (attraction {:.0f}, style {:.1f}, fear {:.1f}, skin {:.1f})", Name(a), sym, att, style, fear, skin);
			UI::EmoteSym(a, sym);
			if (std::string_view(sym) == "fheart") { std::scoped_lock l(Lock()); FriendCare(a, GetRel(a), "passby", 1); }
			lastAny = t;
			return;   // one at a time
		}
	}

	void TickBody();
	// for the hitch run: Heartbound's whole once-a-second pass runs on the game's main thread - any pass over 1 ms is logged
	void Tick()
	{
		// paused (inventory, map, console, MCM): nothing in the world moves, so there is nothing to look at
		if (auto ui = RE::UI::GetSingleton(); ui && ui->GameIsPaused()) { pending = false; return; }
		const auto t0 = std::chrono::steady_clock::now();
		{
			Snapshot snap;
			SyncDialogueConditions();
			TickBody();
		}
		const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
		static long long worst = 0;
		if (us > 1000) spdlog::warn("tick: Heartbound's pass took {:.2f} ms (main thread)", us / 1000.0);
		if (us > worst) { worst = us; if (worst > 300) spdlog::info("tick: slowest pass so far {:.2f} ms", worst / 1000.0); }
	}
	void TickBody()
	{
		pending = false;
		if (HBOff()) return;   // (1.1) prepared for removal: nothing happens any more
		if (Cfg("paused")) return;   // (1.2) paused by the player (long quest conversations): nothing starts
		if (OverlayOpen()) return;   // (1.2) an overlay window is open (OAR editor, OBody, other ImGui menus): the game is frozen, nothing starts
		auto p = P();
		if (!p || !p->Is3DLoaded()) return;
		std::scoped_lock l(Lock());
		const double now = Now();
		DailyUpkeep();
		LegendeTick();
		LifeTick(p);   // before 'last seen' is refreshed: how long you were away matters for her greeting
		PassBy(p);
		// who is around: remember, detect vanilla weddings
		static auto married = RE::TESForm::LookupByID<RE::TESFaction>(0xC6472);
		for (auto a : NearbyActors(3000.0f)) {
			Rel* r = FindRel(a->GetFormID());
			if (!r) {
				// (1.2) never met in Heartbound, but your lover in Amorous Adventures / On Demand: taken over as your partner now
				if (!AmorousLover(a) || a->IsDead() || a->IsChild()) continue;
				r = &GetRel(a);
				if (r->stage >= kPartner) Toast(Fill("♥ {n} is your partner now.", a), 4);
			}
			r->lastSeen = now;
			LegendeHearStories(a, *r, 0.25, false);   // (1.1) rumours reach the people around you too - every few hours
			if (married && a->IsInFaction(married)) {
				// (1.3.1) once only: Skyrim never takes the marriage back, so after a breakup or "forget everything" {he} would be
				// "married" again a second later
				if (!r->wedSeen && r->stage < kMarried) {
					r->stage = kMarried;
					Toast(Fill("♥ You are married. {n} is yours now.", a), 4);
					StressAdd(-15.0f, "your wedding");   // (1.2.8)
				}
				r->wedSeen = 1;
			}
			// became lovers in Amorous Adventures since Heartbound met them: partners here too (once)
			if (AmorousImport(a, *r)) Toast(Fill("♥ {n} is your partner now.", a), 4);
			OnDemandBreakup(a, *r);   // (1.2) you broke up in OStim On Demand: here too
			// (1.3.1) every end of a partnership, whoever ended it and however: the other mods let go too (EndedHere)
			bool ended = false;
			if (r->stage >= kPartner) r->wasPartner = 1;
			else if (r->wasPartner) { r->wasPartner = 0; ended = true; EndedHere(a, *r); }
			// Skyrim's own relationship rank follows the bond: friend 1, in love 2, partner / engaged / married 4 = lover;
			// (1.1) friends in Heartbound's friendship: friend and good friend 1, close friend 2 (confidant), best friend 3 (ally) - never lover
			{
				int rank = r->friendMode ? FriendRank(*r) : r->stage >= kPartner ? 4 : r->stage >= kSmitten ? 2 : r->stage >= kFriend ? 1 : 0;
				int down = 0;
				if (r->movedOn || (r->heartbroken && r->stage < kPartner)) { rank = std::min(rank, 1); down = 1; }
				if (ended) { rank = std::min(rank, 3); down = 1; }   // (1.3.1) from lover down, or On Demand takes {him} back after the next scene
				const int code = rank * 2 + down;
				if (auto it = sentRank.find(a->GetFormID()); it == sentRank.end() || it->second != code) {
					sentRank[a->GetFormID()] = code;
					SendEvent("HB_Initiative", "rank", static_cast<float>(code), a);
				}
			}
		}
		TogetherAndDanger(now);
		BanterWatch();   // (1.4)
		MeetingTick();
		// whoever lives with you greets you when you come home - she comes over first
		if (!busy)
			for (auto a : NearbyActors(3000.0f))
				if (Rel* r = FindRel(a->GetFormID()); r && r->greetPending && !a->IsInCombat()) { BondMoment(a, *r); break; }
		if (auto g = MeetingGuide(); g != lastGuide) { lastGuide = g; UI::SetGuide(g); }

		if (busy) {
			if (RealNow() - busySince > 150.0) { spdlog::info("busy timeout - released"); busy = false; }
			return;
		}
		const double rn = RealNow();
		if (nextPartner == 0) { nextPartner = rn + 40.0; nextAdmirer = rn + 60.0; }

		// lying down in a bed (Go To Bed) or sitting: let Papyrus decide whether a partner comes along
		if (auto st = p->AsActorState(); st && st->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal) {
			auto fh = p->GetOccupiedFurniture();
			auto f = fh.get();
			if (f && f->GetFormID() != lastFurniture && (st->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSitting || st->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSleeping)) {
				lastFurniture = f->GetFormID();
				if (Cfg("bed") && MenusClear() && !p->IsInCombat()) {
					SetBusy(true);
					SendEvent("HB_Initiative", "furniture", 0, f.get());
				}
			}
			return;
		}
		lastFurniture = 0;

		if (!PlayerFree(false)) return;
		if (UI::PromptOpen()) return;
		if (BanterTick(rn)) return;   // (1.4) banter: a remark, or two partners talking
		if (Cfg("initiative") && rn >= nextPartner) {
			nextPartner = rn + FreqSeconds() * (0.7 + Rand01() * 0.6);
			if (PartnerInitiative()) return;
		}
		const int adm = Cfg("admirers");
		if (adm > 0 && rn >= nextAdmirer) {
			nextAdmirer = rn + (adm == 1 ? 520.0 : adm == 3 ? 140.0 : 280.0) * (0.7 + Rand01() * 0.6);
			Admirers();
		}
	}

	bool ActorFreePub(RE::Actor* a, bool seatedOk) { return ActorFree(a, seatedOk); }

	void SetInGame() { inGame = true; }
	void Start()
	{
		std::thread([] {
			for (;;) {
				std::this_thread::sleep_for(std::chrono::milliseconds(1000));
				if (!inGame) continue;
				if (pending.exchange(true)) continue;
				if (auto t = SKSE::GetTaskInterface()) t->AddTask([] { Tick(); });
				else pending = false;
			}
		}).detach();
	}

	// (1.2) test: would Heartbound start something right now - and if not, why (quest scenes, cutscenes, after a talk)
	// (1.3.1) Tester: after "forget everything" Lydia became a partner again after every hug. Skyrim's relationship rank stayed
	// at 4 (lover) - Heartbound lowers it only for someone who moved on - and OStim On Demand took a rank-4 person back
	// into its lover faction after each OStim scene; Heartbound then took {him} over from there. Now the rank goes down
	// from lover to ally (3, as a housecarl's or a follower's; nothing lower is touched) and On Demand's lover faction is left.
	void ForgetRank(RE::Actor* a)
	{
		if (!a) return;
		const int code = 3 * 2 + 1;   // want 3, lowering allowed
		sentRank[a->GetFormID()] = code;
		SendEvent("HB_Initiative", "rank", static_cast<float>(code), a);
		spdlog::info("forget: {} - Skyrim's relationship rank down from lover to ally (3), out of On Demand's lover faction", Name(a));
	}

	std::string QuietReport(RE::Actor* a)
	{
		auto p = P();
		auto cm = RE::ControlMap::GetSingleton();
		auto ui = RE::UI::GetSingleton();
		auto sceneName = [](RE::Actor* x) -> std::string {
			auto s = x ? x->GetCurrentScene() : nullptr;
			if (!s) return "-";
			auto ed = s->GetFormEditorID();
			return (ed && *ed) ? ed : std::format("{:08X}", s->GetFormID());
		};
		auto pc = RE::PlayerControls::GetSingleton();
		return std::format("playerFree {} | playerScene {} | moveCtl {} actCtl {} actHandlerOff {} | dialogue {} menusClear {} | {} | {} free {} scene {}",
			PlayerFree(false), sceneName(p), cm ? cm->IsMovementControlsEnabled() : false, cm ? cm->IsActivateControlsEnabled() : false,
			pc && pc->activateHandler ? pc->activateHandler->disabled : false,
			ui ? ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) : false, MenusClear(), OverlayReport(), a ? Name(a) : "-", a ? ActorFree(a) : false, sceneName(a));
	}
}
