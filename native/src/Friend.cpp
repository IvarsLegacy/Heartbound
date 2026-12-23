// Heartbound - friendship (1.1): a system of its own beside the romance.
// Both have to agree to be friends; from then on there is no romance between you (the romance values are frozen, not lost).
// Friend -> good friend -> close friend -> best friend (by agreement, limited by a setting). Friendship has to be cared for,
// but forgives more than love does. Best friends may agree to "friends with benefits". From close friend on you may ask
// "maybe you're more to me than a friend" - no shortcut: yes, "let's talk another time", or no.
#include "HB.h"

namespace HB
{
	namespace
	{
		float Cl(float v, float lo = 0.0f, float hi = 100.0f) { return v < lo ? lo : (v > hi ? hi : v); }
		int ClampI(float v, int lo = 2, int hi = 97) { const int i = static_cast<int>(v + 0.5f); return i < lo ? lo : (i > hi ? hi : i); }

		// Legende (and any other mod) may listen: ModEvent HB_FriendChanged - sender NPC, str what happened, num friendship level
		void FriendEvent(RE::Actor* a, const char* what, int level)
		{
			if (a) SendEvent("HB_FriendChanged", what, static_cast<float>(level), a);
		}

		int LevelFor(float bond) { return bond >= 70.0f ? 2 : bond >= 40.0f ? 1 : 0; }

		// how much of the old romance is still there: frozen desire, affection, spark and the character
		float MoreScore(RE::Actor* a, const Rel& r)
		{
			const int pers = GetTraits(a).pers;
			const float pm = pers == kRomantic ? 12.0f : pers == kInfatuated ? 18.0f : pers == kPassionate ? 8.0f : pers == kDevoted ? 5.0f : pers == kProud ? -8.0f : 0.0f;
			return r.fFrozenDesire * 0.45f + r.aff * 0.25f + r.fBond * 0.15f + r.spark * 0.5f + pm + (r.fwb ? 5.0f : 0.0f);
		}

		void BecomeMore(RE::Actor* a, Rel& r)
		{
			r.friendMode = 0; r.fwb = 0; r.fMore = 0;
			FriendEvent(a, "more", r.fLevel);
			r.stage = kSmitten; r.confessed = true; r.secret = false; r.friendzoned = false; r.heartbroken = false;
			r.desire = std::max(r.fFrozenDesire, 35.0f);
			r.aff = std::max(r.aff, 55.0f);
			r.trust = Cl(r.trust + 5.0f);
			Face(a, "love", 6);
			Toast(Fill("♥ {n} feels the same way. You are more than friends now.", a), 4);
			spdlog::info("friendship: {} -> more than friends (desire {:.0f})", Name(a), r.desire);
		}

		void SetLevel(RE::Actor* a, Rel& r, int lvl, bool announce)
		{
			if (lvl == r.fLevel) return;
			const int old = r.fLevel;
			r.fLevel = lvl;
			spdlog::info("friendship: {} level {} -> {} (bond {:.0f})", Name(a), old, lvl, r.fBond);
			if (!announce) return;
			if (lvl > old) {
				Toast(Fill(lvl == 1 ? "{n} and you are good friends now." : "{n} and you are close friends now.", a), 6);
				Face(a, "smile", 5);
			} else if (old == 3) {
				Toast(Fill("You and {n} have drifted apart. Still close - but no longer best friends.", a), 2);
			} else {
				Toast(Fill("Your friendship with {n} has cooled a little.", a), 2);
			}
		}
	}

	float Likeability(RE::Actor* a)
	{
		if (!a) return 0.0f;
		const auto t = GetTraits(a);
		const Rel* r = FindRel(a->GetFormID());
		float v = 22.0f + Charm() * 0.4f;
		if (r) v += r->aff * 0.15f + r->fBond * 0.15f + r->trust * 0.05f - r->fear * 0.6f;
		if (t.pers == kPlayful || t.pers == kDevoted) v += 5.0f;
		if (t.pers == kProud || t.pers == kDomineering) v -= 5.0f;
		if (const auto lm = GetLegendeMod(a); lm.valid) v += lm.charm * 0.8f + lm.friendliness * 1.2f + lm.attraction * 0.2f;   // your name goes before you (Legende): as a mate, apart from romance
		return Cl(v);
	}

	bool FriendlyOnly(RE::Actor* a)
	{
		if (!a) return false;
		const Rel* r = FindRel(a->GetFormID());
		if (r && r->stage >= kPartner) return false;
		return !InterestAllowed(a);   // a friend you agreed on, or someone who isn't drawn to you that way
	}

	void FriendStart(RE::Actor* a, Rel& r)
	{
		r.friendMode = 1; r.fwb = 0; r.fMore = 0;
		r.fFrozenDesire = r.desire;
		r.secret = false; r.confessed = false; r.heartbroken = false;
		r.stage = kFriend;
		r.fBond = std::max(r.fBond, Cl(r.aff * 0.5f, 20.0f, 60.0f));
		r.fLevel = LevelFor(r.fBond);
		r.fLastAsk = Now();
		r.fDeclinedBond = -1.0f;
		Face(a, "smile", 5);
		Toast(Fill(std::string("{n} and you are friends now - ") + FriendLevelName(r.fLevel) + ".", a), 6);
		FriendEvent(a, "friends", r.fLevel);
		spdlog::info("friendship: {} agreed (bond {:.0f}, frozen desire {:.0f})", Name(a), r.fBond, r.fFrozenDesire);
	}

	void FriendNpcOfferAnswer(RE::Actor* a, Rel& r, const std::string& ans)
	{
		if (!a || r.friendMode) return;
		if (ans == "a") {
			Quote(a, Pick({ "Ha! I knew you'd say yes. Friends, then.", "Good. I don't say that to just anyone, you know.", "Then that's settled. Friends." }), 6);
			FriendStart(a, r);
		} else {
			r.fLastAsk = Now() + 2.0;   // no answer: maybe another day
			if (ans == "b") {
				// a no is a no: {he} won't ask again - unless you two grow closer as friends after all
				r.fDeclinedBond = r.fBond;
				r.aff = Cl(r.aff - 1.0f);
				Quote(a, "Oh. …Alright. No hard feelings.", 2);
				Face(a, "sad", 3);
			}
		}
		spdlog::info("friendship: {} offered friendship -> {}", Name(a), ans);
	}

	const char* FriendLevelName(int level)
	{
		switch (level) {
		case 1: return "Good friend";
		case 2: return "Close friend";
		case 3: return "Best friend";
		default: return "Friend";
		}
	}

	int BestFriendCount()
	{
		std::scoped_lock l(Lock());
		int n = 0;
		for (auto& [id, r] : AllRels())
			if (r->friendMode && r->fLevel >= 3) ++n;
		return n;
	}

	int FriendRank(const Rel& r) { return r.fLevel >= 3 ? 3 : r.fLevel == 2 ? 2 : 1; }   // never 4 (lover)

	int FriendEval(RE::Actor* a, const Rel& r, const std::string& act, std::string& why)
	{
		const double now = Now();
		const auto t = GetTraits(a);
		auto need = [&](bool ok, const std::string& w) { if (!ok && why.empty()) why = w; return ok; };
		const bool strained = now < r.fStrainUntil;
		int c = -1;
		if (act == "fr_offer") {
			need(!r.friendMode, Fill("You and {n} are already friends.", a));
			need(r.stage < kPartner, "You are a couple. A friendship of its own would mean ending that first.");
			need(!r.affair, Fill("Not while you and {n} are secret lovers.", a));
			need(r.stage >= kFriend || r.aff >= 30.0f, "You don't know each other well enough yet.");
			need(now - r.fLastAsk > 1.0, Fill("You only just asked {him}. Give it a day.", a));
			float v = 35.0f + r.aff * 0.6f + r.trust * 0.25f + r.fBond * 0.3f;
			if (const auto lm = GetLegendeMod(a); lm.valid) v += lm.charm * 0.5f + lm.friendliness;   // reputation: some want a hero for a friend, thieves like a rogue
			if (r.stage == kSmitten && InterestAllowed(a)) v -= 30.0f;   // {he} hoped for more than that
			if (r.heartbroken || r.movedOn) v += 10.0f;
			if (r.friendzoned) v += 25.0f;                              // {he} said it first
			if (t.pers == kDevoted || t.pers == kPlayful) v += 6.0f;
			c = ClampI(v, 5, 97);
		} else if (act == "fr_best") {
			need(r.friendMode, "You aren't friends yet.");
			need(r.fLevel < 3, "You already are best friends.");
			need(r.fLevel >= 2, "Only close friends can become best friends.");
			need(r.fBond >= 85.0f, Fill("Your friendship has to grow a little more first.", a));
			const int maxB = Cfg("maxBest");
			need(maxB == 0 || BestFriendCount() < maxB, maxB == 1 ? "You already have a best friend (Settings: Friends)." : "You already have as many best friends as you set (Settings: Friends).");
			need(now - r.fLastAsk > 2.0, "Give it a few days before you ask again.");
			c = ClampI(40.0f + r.trust * 0.5f + (r.fBond - 85.0f) * 2.0f, 5, 98);
		} else if (act == "fr_plus") {
			need(r.friendMode && r.fLevel >= 3, "Only between best friends.");
			need(!r.fwb, "You already are.");
			need(OrientationFits(a), Fill("{He} doesn't see you that way - not even between friends.", a));
			need(now - r.fLastAsk > 1.0, "You only just asked. Give it a day.");
			const int pers = t.pers;
			const float pm = (pers == kPassionate || pers == kBold || pers == kPlayful) ? 15.0f : pers == kShy ? -15.0f : pers == kDevoted ? -20.0f : pers == kRomantic ? -10.0f : 0.0f;
			c = ClampI(10.0f + t.libido * 0.4f + Attraction(a) * 0.3f + r.fFrozenDesire * 0.2f + pm, 3, 95);
		} else if (act == "fr_plus_end") {
			need(r.fwb, "There is nothing to end.");
			c = 100;
		} else if (act == "fr_more") {
			need(r.friendMode, "You aren't friends.");
			need(r.fLevel >= 2, "Only once you are close friends.");
			need(r.fMore == 0, Fill("{He} is still thinking about it. Give {him} time - {he} will come back to it.", a));
			need(now - r.fLastMore > 20.0, Fill("Too soon. {He} told you how {he} feels.", a));
			c = 100;   // the answer is {his}: yes, later or no (decided in FriendApply)
		} else if (act == "fr_end") {
			need(r.friendMode, "You aren't friends.");
			need(r.lifeState < 2, Fill("{He} lives with you. Ask {him} to move out first.", a));
			c = 100;
		}
		if (strained && c > 0 && c < 100) c = std::max(2, c - 30);
		if (act == "fr_offer" || act == "fr_best" || act == "fr_plus") need(!strained, Fill("Things between you and {n} are strained right now.", a));
		return why.empty() ? c : -1;
	}

	int FriendApply(RE::Actor* a, Rel& r, const std::string& act, bool ok)
	{
		const double now = Now();
		const auto t = GetTraits(a);
		if (act == "fr_offer") {
			r.fLastAsk = now;
			if (ok) {
				Quote(a, Pick({ "Friends? …Yes. I'd like that. Truly.", "Ha! I thought we already were. But yes - friends.", "A friend I can count on? That's worth more than gold." }), 6);
				FriendStart(a, r);
				return 1;
			}
			const bool hoped = r.stage == kSmitten && InterestAllowed(a);
			Quote(a, hoped ? "Just friends? I… I hoped for something else. Let me think." : "Let's get to know each other better first.", 2);
			Face(a, hoped ? "sad" : "puzzled", 4);
			if (hoped) r.lastHurt = now;
			return 0;
		}
		if (act == "fr_best") {
			r.fLastAsk = now;
			if (ok) {
				SetLevel(a, r, 3, false);
				r.trust = Cl(r.trust + 5.0f);
				Quote(a, Pick({ "Best friends. Through everything - I mean it.", "You and me. Whatever comes. Best friends.", "I was hoping you'd say that. You're my best friend too." }), 1);
				Face(a, "love", 5);
				Toast(Fill("{n} is your best friend now.", a), 6);
				FriendEvent(a, "best", 3);
				return 1;
			}
			Quote(a, "Best friends? I… not yet. Give it time.", 2);
			Face(a, "puzzled", 3);
			return 0;
		}
		if (act == "fr_plus") {
			r.fLastAsk = now;
			if (ok) {
				r.fwb = 1;
				Quote(a, Pick({ "Friends who… well. Why not? As long as it doesn't change us.", "Ha. I wondered when one of us would say it. Yes.", "Just between us. And we stay friends - promise me." }), 1);
				Face(a, "blush", 5);
				Toast(Fill("You and {n}: best friends - with benefits.", a), 6);
				return 1;
			}
			Quote(a, t.pers == kShy ? "I - no. No, I couldn't. Let's forget you asked." : "No. I don't want to risk what we have.", 2);
			Face(a, "puzzled", 4);
			r.fBond = Cl(r.fBond - 2.0f);
			return 0;
		}
		if (act == "fr_plus_end") {
			r.fwb = 0;
			Quote(a, "Alright. Just friends again. Nothing changes between us.", 1);
			Toast(Fill("You and {n} are just friends again.", a), 6);
			return 1;
		}
		if (act == "fr_end") {
			const int former = r.fLevel;   // Legende: ending a close or best friendship counts as a broken heart
			r.friendMode = 0; r.fwb = 0; r.fMore = 0; r.fLevel = 0; r.fBond = 0.0f;
			r.desire = std::min(r.desire, r.fFrozenDesire);
			r.aff = Cl(r.aff - 20.0f); r.trust = Cl(r.trust - 20.0f); r.lastHurt = now;
			Quote(a, "…If that's what you want. I thought we were friends.", 2);
			Face(a, "sad", 5);
			Toast(Fill("You ended your friendship with {n}.", a), 2);
			FriendEvent(a, "ended", former);
			return 1;
		}
		if (act == "fr_more") {
			r.fLastMore = now;
			if (!OrientationFits(a) || r.movedOn) {
				Quote(a, "You mean a lot to me. But not like that - I'm sorry. You're my friend.", 2);
				Face(a, "sad", 4);
				spdlog::info("friendship: {} more -> no (not that way)", Name(a));
				return 0;
			}
			const float score = MoreScore(a, r);
			const float pYes = Cl(score - 15.0f, 5.0f, 85.0f) / 100.0f;
			const bool thinker = t.pers == kShy || t.pers == kProud || t.pers == kDevoted;
			const float pLater = (1.0f - pYes) * (thinker ? 0.5f : 0.3f);
			const float roll = Rand01();
			spdlog::info("friendship: {} more score {:.0f} yes {:.0f}% later {:.0f}% roll {:.2f}", Name(a), score, pYes * 100, pLater * 100, roll);
			if (roll < pYes) {
				Quote(a, Pick({ "…You too? I never dared to say it.", "More than a friend? I - yes. I've felt it for a while.", "I hoped you'd say that one day." }), 1);
				BecomeMore(a, r);
				return 1;
			}
			if (roll < pYes + pLater) {
				r.fMore = 1; r.fMoreDay = now + 2.0 + Rand01() * 2.0;
				Quote(a, "Oh… I didn't know. Let me think about it - we'll talk another time, alright?", 2);
				Face(a, "puzzled", 5);
				Toast(Fill("{n} needs time to think. {He} will come back to it.", a), 6);
				return 0;
			}
			r.fStrainUntil = now + 3.0;
			r.fBond = Cl(r.fBond - 10.0f);
			Quote(a, "I… no. I'm sorry. Can we pretend you never asked?", 2);
			Face(a, "sad", 5);
			Toast(Fill("{n} doesn't feel the same. Your friendship is strained for a while.", a), 2);
			return 0;
		}
		return -1;
	}

	bool FriendMoreAnswer(RE::Actor* a, Rel& r)
	{
		if (!a || !r.friendMode || r.fMore != 1 || Now() < r.fMoreDay) return false;
		if (!InReach(a, 300.0f)) return false;   // {he} says it face to face
		r.fMore = 0;
		const float pYes = Cl(MoreScore(a, r) + 5.0f, 10.0f, 92.0f) / 100.0f;
		if (Rand01() < pYes) {
			Quote(a, "I've thought about what you said. About us. …I want that too.", 1);
			BecomeMore(a, r);
		} else {
			r.fLastMore = Now();
			Quote(a, "I've thought about what you asked. I'd rather keep what we have. You're too important to me to lose.", 2);
			Face(a, "sad", 4);
			Toast(Fill("{n} would rather stay friends.", a), 6);
		}
		return true;
	}

	void FriendCare(RE::Actor* a, Rel& r, const std::string& act, int result)
	{
		if (!a || result != 1 || r.stage >= kPartner) return;   // (1.1) friendship grows with everyone - before and after you agree on it
		float g = 0.0f;
		if (act == "talk") g = 2.0f;
		else if (act == "compliment") g = 1.0f;
		else if (act == "gift") g = 3.0f;
		else if (act == "hug" || act == "i_hug") g = 2.0f;
		else if (act == "dinner") g = 4.0f;
		else if (act == "dance") g = 3.0f;
		else if (act == "i_sit_drink" || act == "i_sit_rain" || act == "i_drink") g = 4.0f;
		else if (act == "i_reunion") g = 3.0f;
		else if (act == "together") g = 1.0f;   // an hour together / a fight side by side
		else if (act == "gesture") g = 1.5f;    // {he} liked your gesture as a person
		else if (act == "passby") g = 1.0f;     // {he} likes the look of you - as a friend
		if (!r.friendMode) g *= 0.7f;           // before you agree on it, it grows a little slower
		if (g <= 0.0f) return;
		const double now = Now();
		if (static_cast<int>(now) != static_cast<int>(r.fLastCare)) r.fCareToday = 0.0f;
		r.fLastCare = now;
		if (now < r.fStrainUntil) g *= 0.5f;
		if (r.fBond >= 70.0f) g *= 0.6f;       // the deep ones take longer
		g = std::min(g, std::max(0.0f, 10.0f - r.fCareToday));   // a friendship grows over days, not in one evening
		if (g <= 0.0f) return;
		r.fCareToday += g;
		r.fBond = Cl(r.fBond + g);
		if (r.friendMode && r.fLevel < 3) {
			const int before = r.fLevel;
			SetLevel(a, r, std::max(r.fLevel, LevelFor(r.fBond)), true);
			if (r.fLevel != before) FriendEvent(a, r.fLevel == 1 ? "good" : "close", r.fLevel);
		}
	}

	void FriendDaily(RE::Actor* a, Rel& r, double absent)
	{
		if (!r.friendMode) return;
		// a friendship forgives more than love: only after a week apart does it slowly fade, and never below 15
		if (absent > 7.0 && r.fBond > 15.0f) r.fBond = std::max(15.0f, r.fBond - 0.3f);
		r.desire = std::max(r.desire, std::min(r.fFrozenDesire, 100.0f));   // frozen: kept as it was
		if (!a) return;
		if (r.fLevel == 3) { if (r.fBond < 55.0f) SetLevel(a, r, LevelFor(r.fBond), true); }
		else if (LevelFor(r.fBond) < r.fLevel) SetLevel(a, r, LevelFor(r.fBond), true);
	}

	std::string FriendAdvice(RE::Actor* fr, bool dry)
	{
		if (!fr) return {};
		std::scoped_lock l(Lock());
		const Rel* me = FindRel(fr->GetFormID());
		if (!me || !me->friendMode) return {};
		std::vector<std::string> lines;
		for (auto& [id, r] : AllRels()) {
			if (id == fr->GetFormID()) continue;
			auto o = RE::TESForm::LookupByID<RE::Actor>(id);
			if (!o || o->IsDead()) continue;
			const bool partner = r->stage >= kPartner;
			// wingman: someone has a crush on you and hasn't said it
			if (r->stage == kSmitten && r->secret)
				lines.push_back(Fill("Between you and me - {n} can't stop looking at you. Do something about it, would you?", o));
			if (!partner) {
				if (r->heartbroken && me->fLevel >= 1) lines.push_back(Fill("{n} is still hurting over you. Give {him} some space.", o));
				continue;
			}
			if (me->fLevel < 1) continue;   // honest words about your love life come from good friends
			if (r->neglected) lines.push_back(Fill("You've hardly been around {n} lately. {He} misses you - more than {he}'d ever tell you.", o));
			if (r->jeal >= 40.0f) lines.push_back(Fill("{n} is jealous, you know. Talk to {him} before it eats {him} up.", o));
			if (r->content < 35.0f) lines.push_back(Fill("{n} doesn't look happy lately. Maybe ask {him} what's wrong?", o));
			if (r->fear >= 20.0f) lines.push_back(Fill("{n} flinches when you raise your voice. Whatever happened - make it right.", o));
			if (me->fLevel >= 2 && GetTraits(o).pers == kDomineering)
				lines.push_back(Fill("Can I be honest? {n} has you on a short leash. Is that really what you want?", o));
			if (r->content >= 80.0f && r->aff >= 80.0f) lines.push_back(Fill("You and {n}… I've never seen you this happy. Don't you dare mess it up.", o));
		}
		if (lines.empty()) return {};
		const std::string pick = lines[static_cast<std::size_t>(Rand01() * lines.size()) % lines.size()];
		if (dry) return pick;
		if (Rel* m = FindRel(fr->GetFormID())) m->fLastAdvice = Now();
		Quote(fr, pick, 6);
		spdlog::info("friendship: {} gives advice: {}", Name(fr), pick);
		return pick;
	}
}
