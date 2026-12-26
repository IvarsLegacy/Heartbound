// Heartbound - life together after falling in love (Fable-style): contentment, everyday words,
// coming home, monthly anniversaries and small wishes. Works the same for Heartbound partners and vanilla spouses.
#include "HB.h"

#include <atomic>
#include <memory>
#include <thread>

namespace HB
{
	namespace
	{
		float Cl(float v) { return v < 0 ? 0 : (v > 100 ? 100 : v); }
		void Mod(float& v, float d) { v = Cl(v + d); }

		enum Wish : int { kNoWish = 0, kWishGift = 1, kWishDinner = 2, kWishTime = 3, kWishNight = 4 };

		double DaysTogether(const Rel& r) { return r.partnerSince < -1e8 ? 0.0 : Now() - r.partnerSince; }
		int Tier(const Rel& r) { const double d = DaysTogether(r); return d < 10 ? 0 : (d < 60 ? 1 : 2); }   // new, settled, long

		// ------------------------------------------------------------ everyday words, by how long you are together and how she feels
		const std::vector<const char*> kNewHappy = {
			"I still can't quite believe you're mine.", "Every time you look at me like that, my heart does a little jump.",
			"I keep smiling for no reason. People are starting to notice.", "Is it silly that I miss you when you're just in the next room?",
			"I told myself I'd play it cool. That lasted about a day." };
		const std::vector<const char*> kSettledHappy = {
			"I like this. Us. The quiet moments most of all.", "You've got that look again. The one where you're planning something reckless.",
			"Funny, isn't it? A while ago I didn't even know you. Now I can't imagine a day without you.",
			"I've got used to your snoring. Don't tell anyone, but I'd miss it.", "Come here a moment. No reason. I just wanted you close.",
			"You're home. Good. Everything's better when you're home." };
		const std::vector<const char*> kLongHappy = {
			"All this time, and you still make me laugh.", "Do you remember how nervous we were in the beginning? Look at us now.",
			"Some days I forget what my life was like before you. I don't want to remember.",
			"I know every scar on you by now. Try not to add more, hm?", "We're good together, you and I. Really good.",
			"Whatever happens out there - you come back to me. That's the deal." };
		const std::vector<const char*> kMorning = {
			"Morning. Stay a moment longer - the world can wait.", "Good morning, love. Did you sleep well?",
			"You look terrible in the morning. I love it." };
		const std::vector<const char*> kEvening = {
			"Long day? Sit with me. Tell me everything.", "The fire's warm. Come, before you fall asleep standing.",
			"Another day survived. Let's call that a victory." };
		const std::vector<const char*> kWorried = {
			"You've been away a lot lately. I worry, you know.", "Sometimes I wonder if you'd notice if I wasn't here anymore.",
			"I miss us. The way we were. Do you?", "You're here, but you're somewhere else. Where are you?" };
		const std::vector<const char*> kMemory = {
			"I was thinking about our first kiss today. You were so nervous.",
			"Remember that dinner at the inn? The bard was awful and I didn't care at all.",
			"I still have every gift you ever gave me. Every single one.",
			"The nights with you... I think about them more than I should." };
		// (1.2.4) OVirginity Reflowered: your first time together, remembered a day or more later
		const std::vector<const char*> kFirstHisLater = {
			"I think about it sometimes - that you were my first. I don't regret a moment of it." };
		const std::vector<const char*> kFirstYoursLater = {
			"I like knowing I was your first. Silly, isn't it? But I do." };
		const std::vector<const char*> kFirstBothLater = {
			"We were each other's first. Whatever comes, nobody can take that from us." };
		// (1.2.5) Fertility Mode Reloaded: while you are expecting, and once the little one is there
		const std::vector<const char*> kCareHis = {
			"The little one kicked today. I think it already knows your voice.", "Have you thought about names? I keep changing my mind." };
		const std::vector<const char*> kCareYours = {
			"Sit down, rest your feet. Let me take care of you for once.", "Have you thought about names? I keep changing my mind." };
		const std::vector<const char*> kChild = {
			"Our little one has your stubbornness. I see it more every day.", "The little one asked about you today. I said you'd be home soon." };

		// ------------------------------------------------------------ wishes
		const char* WishText(int kind, int cat)
		{
			switch (kind) {
			case kWishGift:
				switch (cat) {
				case 0: return "You know what would make me happy? Something pretty to wear. A ring, a necklace... I'm not picky. Well, a little.";
				case 1: return "I miss flowers. Real ones. If you see some out there... think of me?";
				case 2: return "I've been craving something good to eat. Bring me a treat, will you?";
				case 3: return "I've read every book in the house twice. Bring me a new one?";
				case 4: return "My blade's seen better days. If you find a good one out there...";
				case 5: return "I need something new to wear. Surprise me - I trust your taste. Mostly.";
				default: return "I've been brewing some ideas. Bring me a potion or two from your travels?";
				}
			case kWishDinner: return "Take me out to dinner soon? Just us. I want to dress up for you.";
			case kWishTime: return "Stay with me for a while, will you? No adventures, no errands. Just us.";
			case kWishNight: return "I want to fall asleep next to you tonight. Or tomorrow. Soon.";
			default: return "";
			}
		}
		const std::vector<const char*> kWishDone = {
			"You remembered. You actually remembered. Come here.", "That's exactly what I wanted. You know me so well.",
			"You listen to me. Do you know how rare that is?" };
		// (1.1) Domineering: the same wishes, as demands
		const char* DemandText(int kind, int cat)
		{
			switch (kind) {
			case kWishGift:
				switch (cat) {
				case 0: return "I want jewelry. Something worthy of me - not some trinket from a market stall.";
				case 1: return "Flowers. Fresh ones. A pity I have to tell you.";
				case 2: return "Bring me something good to eat. The best you can find. I'll know if it isn't.";
				case 3: return "I'm bored. Bring me a book. A good one.";
				case 4: return "My blade is a disgrace. Bring me a proper one.";
				case 5: return "I need something new to wear. Something that does me justice.";
				default: return "Bring me potions. Good ones. I won't ask twice.";
				}
			case kWishDinner: return "You'll take me out to dinner. Soon. Somewhere worthy of me.";
			case kWishTime: return "You'll stay with me for a while. No running off. Your errands can wait - I can't.";
			case kWishNight: return "You'll spend the night with me. Tonight, or tomorrow. I'm not asking.";
			default: return "";
			}
		}
		const std::vector<const char*> kDemandMissed = {
			"I told you what I wanted. You ignored me. Don't you ever do that again.",
			"One thing. I asked for ONE thing. Do you think I'm someone you can forget?",
			"You disappoint me. I don't forget disappointments." };
		const std::vector<const char*> kWishMissed = {
			"I asked you for one small thing. Never mind. It doesn't matter.", "You forgot, didn't you? ...It's fine. I'm fine.",
			"I suppose you had more important things to do." };

		// ------------------------------------------------------------ anniversaries
		const std::vector<const char*> kAnniv = {
			"Do you know what today is? A month since... well. Since us. Another one.",
			"Today is our day. Did you think I'd forget? I never forget.",
			"Another month with you. I think that calls for something special, don't you?" };
		const std::vector<const char*> kAnnivGift = {
			"For our day? Oh... you remembered. I love you. I really do.",
			"You didn't forget. Of course you didn't. Come here, you." };
		const std::vector<const char*> kAnnivForgot = {
			"Yesterday was our day. You forgot. ...I'll forgive you. This time.",
			"Our day came and went. I waited all evening, you know." };

		// ------------------------------------------------------------ coming home
		const std::vector<const char*> kHomeShort = {
			"There you are. I was starting to wonder.", "Back already? Good. I didn't like the quiet." };
		const std::vector<const char*> kHomeLong = {
			"Gods, you were gone so long. Let me look at you. Are you hurt?",
			"Every night I looked at the door. Every single night. Don't do that to me again.",
			"You're back. You're really back. I was so worried." };
		const std::vector<const char*> kHomeGiftHope = {
			"Did you bring me anything? I'm joking. ...Mostly joking.", "You came back. That's the best gift. Though if you brought something..." };

		void Speak3(RE::Actor* a, const std::vector<const char*>& pool, int kind, const char* face)
		{
			Quote(a, Pick(pool), kind);
			if (face) Face(a, face, 5);
		}

		bool Fulfilled(const Rel& r)
		{
			switch (r.wishKind) {
			case kWishDinner: return static_cast<float>(r.meetings) > r.wishBase;
			case kWishTime: return r.together >= r.wishBase + 3.0f;
			case kWishNight: return static_cast<float>(r.nights) > r.wishBase;
			default: return false;   // gifts are checked when given
			}
		}

		void WishDone(RE::Actor* a, Rel& r)
		{
			r.wishKind = kNoWish; r.wishUntil = -1;
			Mod(r.content, 15); Mod(r.aff, 3); Mod(r.trust, 3);
			if (a) { Speak3(a, kWishDone, 1, "love"); Toast(Fill("♥ You made {n}'s wish come true.", a), 1); }
			spdlog::info("bond: wish fulfilled {}", a ? Name(a) : "?");
		}
	}

	// ================================================================ called from the game
	void BondCare(RE::Actor*, Rel& r, float amount)
	{
		if (r.stage < kPartner) return;
		Mod(r.content, amount);
	}

	// one game day passed (absent: days since you last saw each other)
	void BondDaily(RE::Actor* a, Rel& r, double absent, double day)
	{
		if (r.stage < kPartner || r.heartbroken) { r.partnerSince = -1e9; return; }
		if (r.partnerSince < -1e8) { r.partnerSince = day; r.content = std::max(r.content, 70.0f); r.annivDone = 0; }
		// contentment: being around helps a little, being away long hurts
		if (absent < 1.0) Mod(r.content, 0.6f);
		else if (absent > 3.0) Mod(r.content, absent > 10.0 ? -3.5f : -2.0f);
		// love itself stays stable as long as she is content - Fable rules
		if (r.content >= 70.0f) r.aff = std::min(95.0f, std::max(r.aff, r.aff + 0.3f));
		else if (r.content < 35.0f) { r.aff = std::max(25.0f, r.aff - 0.6f); Mod(r.trust, -0.3f); }
		if (r.content < 25.0f && absent > 3.0) r.neglected = true;
		// wishes: fulfilled by now? missed?
		if (r.wishKind != kNoWish) {
			if (Fulfilled(r)) WishDone(a, r);
			else if (day > r.wishUntil) { r.wishKind = kNoWish; r.wishMissed = true; Mod(r.content, a && GetTraits(a).pers == kDomineering ? -12.0f : -6.0f); }
		}
		// anniversary missed (no gift on the day)
		if (r.annivDay >= 0 && day > r.annivDay + 0.99 && !r.annivGift) { r.annivForgot = true; r.annivDay = -1; Mod(r.content, -4); }
	}

	// a gift was given (cat = best category, loved = her favourite)
	void BondGift(RE::Actor* a, Rel& r, int cat, bool loved)
	{
		if (r.stage < kPartner) return;
		Mod(r.content, loved ? 12.0f : 7.0f);
		if (r.annivDay >= 0 && static_cast<int>(Now()) == static_cast<int>(r.annivDay) && !r.annivGift) {
			r.annivGift = true; Mod(r.content, 12); Mod(r.aff, 4);
			Speak3(a, kAnnivGift, 1, "love");
		}
		if (r.wishKind == kWishGift && cat == r.wishCat) WishDone(a, r);
	}

	// the reunion prompt was answered: a = embrace, x = quick hello, b = turned away
	void BondReunion(RE::Actor* a, Rel& r, const std::string& ans, double awayDays)
	{
		if (r.stage < kPartner) return;
		if (ans == "a") Mod(r.content, 6); else if (ans == "x") Mod(r.content, 2); else Mod(r.content, -8);
		if (ans != "b") {
			if (awayDays >= 7) Speak3(a, kHomeLong, 1, "love");
			else if (Rand01() < 0.5f) Speak3(a, Rand01() < 0.35f ? kHomeGiftHope : kHomeShort, 1, "smile");
		}
	}

	// ================================================================ household (what a vanilla marriage gives - for every Heartbound spouse)
	namespace
	{
		const std::vector<const char*> kMeal = {
			"I made you something. Eat, before it gets cold.", "Sit. Eat. You look like you haven't had a proper meal in days.",
			"Here - I cooked. Don't make that face, it's good." };
		const std::vector<const char*> kIncome = {
			"Here, take this. I sold a few things while you were away. We're a team, aren't we?",
			"I've been putting a little aside. Take it - you'll need it more than I do out there." };

		bool Household(RE::Actor* a, Rel& r)
		{
			auto p = RE::PlayerCharacter::GetSingleton();
			auto cell = p ? p->GetParentCell() : nullptr;
			if (!p || !cell || !cell->IsInteriorCell()) return false;
			const double now = Now();
			const int today = static_cast<int>(now);
			const float h = Hour();
			static auto married = RE::TESForm::LookupByID<RE::TESFaction>(0xC6472);
			const bool vanillaSpouse = married && a->IsInFaction(married);   // the vanilla wife already cooks when asked
			if (!vanillaSpouse && r.mealDay != today && ((h >= 6 && h < 10) || (h >= 17 && h < 21)) && r.content >= 40.0f) {
				if (auto meal = RE::TESForm::LookupByID<RE::AlchemyItem>(0xCD614)) {   // FoodMarriageMeal, "Homecooked Meal"
					r.mealDay = today;
					p->AddObjectToContainer(meal, nullptr, 1, nullptr);
					Quote(a, Pick(kMeal), 1);
					Face(a, "smile", 5);
					Toast("Homecooked Meal added.", 0);
					return true;
				}
			}
			if (r.stage >= kMarried && r.content >= 50.0f && now - r.lastIncome > 4.0 + Rand01() * 3.0) {
				if (auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF)) {
					r.lastIncome = now;
					const int amount = 40 + static_cast<int>(Rand01() * 90.0f);
					p->AddObjectToContainer(gold, nullptr, amount, nullptr);
					Quote(a, Pick(kIncome), 1);
					Toast(Tf("{0} gold added.", { std::to_string(amount) }), 0);
					return true;
				}
			}
			return false;
		}
	}

	void BondRested()
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		auto spell = RE::TESForm::LookupByID<RE::SpellItem>(0xCDA1D);   // MarriageRested, "Lover's Comfort"
		if (!p || !spell) return;
		SKSE::GetTaskInterface()->AddTask([p, spell] {   // magic only on the game thread
			if (auto caster = p->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant))
				caster->CastSpellImmediate(spell, false, p, 1.0f, false, 0.0f, nullptr);
		});
		spdlog::info("bond: Lover's Comfort");
	}

	// her own little moment while you are together: anniversary, wish, a missed wish, everyday words. true = she said something
	bool BondMoment(RE::Actor* a, Rel& r)
	{
		if (!r.greetPending && !r.babyNews && (r.stage < kPartner || r.heartbroken || r.partnerSince < -1e8)) return false;
		auto p = RE::PlayerCharacter::GetSingleton();
		if (!p || a->GetParentCell() != p->GetParentCell() || !a->Is3DLoaded()) return false;
		// only face to face: if she is further away she comes over first, then she says it
		const float dist = a->GetPosition().GetDistance(p->GetPosition());
		if (dist > 260.0f) {
			// only real news are worth crossing the room for: new hair, the anniversary, a forgotten one, a missed wish
			const int months = static_cast<int>((Now() - r.partnerSince) / 30.0);
			const bool hasNews = r.greetPending || r.babyNews || (r.lastHair != 0 && HairId() != r.lastHair) || (months >= 1 && months > r.annivDone) || r.annivForgot || r.wishMissed;
			if (hasNews && dist < 2500.0f && !AI::busy && !a->IsInCombat() && !p->IsInCombat()) {
				AI::SetBusy(true);
				spdlog::info("{} has something to tell you - she comes over first (distance {:.0f})", Name(a), dist);
				SendEvent("HB_Initiative", "come_talk", 0.0f, a);
			}
			return false;
		}
		const double now = Now();
		const int today = static_cast<int>(now);
		if (BabyWords(a, r)) { r.lastLife = now; return true; }   // (1.2.5) news about your child comes first
		if (HomeNews(a, r)) { r.lastLife = now; return true; }
		if (r.stage < kPartner || r.heartbroken || r.partnerSince < -1e8) return false;
		if (NoticeHair(a, r)) { r.lastLife = now; return true; }
		// monthly anniversary
		const int months = static_cast<int>((now - r.partnerSince) / 30.0);
		if (months >= 1 && months > r.annivDone) {
			r.annivDone = months; r.annivDay = today; r.annivGift = false;
			LegendeAct("devoted_partner", months % 12 == 0 ? 1.0f : 0.5f, a);   // (1.1) a good rumour: you stay true
			Speak3(a, kAnniv, 1, "love");
			Toast(Fill("♥ Today is your anniversary with {n}. A gift would mean a lot.", a), 4);
			return true;
		}
		if (r.annivForgot) { r.annivForgot = false; Speak3(a, kAnnivForgot, 2, "sad"); return true; }
		if (Household(a, r)) return true;
		const bool demands = GetTraits(a).pers == kDomineering;   // (1.1) she doesn't wish - she demands, more often, and remembers when you fail
		if (r.wishMissed) {
			r.wishMissed = false;
			if (demands) { Mod(r.aff, -3); Speak3(a, kDemandMissed, 2, "angry"); } else Speak3(a, kWishMissed, 2, "sad");
			return true;
		}
		// a new wish every few days
		if (r.wishKind == kNoWish && now - r.lastWish > (demands ? 2.5 + Rand01() * 2.0 : 5.0 + Rand01() * 4.0)) {
			r.lastWish = now;
			const float roll = Rand01();
			r.wishKind = roll < 0.45f ? kWishGift : roll < 0.65f ? kWishDinner : roll < 0.85f ? kWishTime : kWishNight;
			r.wishCat = GetTraits(a).likes;
			r.wishBase = r.wishKind == kWishDinner ? static_cast<float>(r.meetings) : r.wishKind == kWishTime ? r.together : static_cast<float>(r.nights);
			r.wishUntil = now + (demands ? 2.0 : 3.0);
			if (demands) {
				Quote(a, DemandText(r.wishKind, r.wishCat), 1);
				Face(a, "annoyed", 4);
				Toast(Fill("{n} demands something of you - see {his} page.", a), 0);
				return true;
			}
			// the women's lines are recorded word for word - a man gets his own wording for the one that only fits a woman
			Quote(a, (!IsFemale(a) && r.wishKind == kWishGift && r.wishCat == 0)
				? "You know what would make me happy? Something fine to wear. A ring, a good belt... I'm not picky. Well, a little."
				: WishText(r.wishKind, r.wishCat), 1);
			Face(a, "smile", 5);
			Toast(Fill("{n} has a wish - see {his} page.", a), 0);
			return true;
		}
		// everyday words
		if (now - r.lastLife < 0.2) return false;
		r.lastLife = now;
		const float h = Hour();
		if (r.content < 40.0f) { Speak3(a, kWorried, 2, "sad"); return true; }
		// (1.2.4) OVirginity: a day or more later {he} talks about your first time together - once, tenderly
		if (r.firstBits && !r.firstTalked && r.firstDay >= 0.0 && now - r.firstDay >= 1.0 && Rand01() < 0.5f) {
			r.firstTalked = 1;
			Speak3(a, r.firstBits == 3 ? kFirstBothLater : r.firstBits == 1 ? kFirstHisLater : kFirstYoursLater, 1, "love");
			return true;
		}
		// (1.2.5) Fertility Mode: while you are expecting {he} asks how you both are, every day or two; later the little one
		if (r.babyState == 1 && now - r.babyDay < 30.0 && now - r.babyCare >= 1.5 && Rand01() < 0.5f) {
			r.babyCare = now;
			Speak3(a, r.babyWho == 2 ? kCareYours : kCareHis, 1, "love");
			return true;
		}
		if (r.children && r.babyState == 2 && Rand01() < 0.15f) { Speak3(a, kChild, 1, "smile"); return true; }
		if (h >= 6 && h < 10 && Rand01() < 0.5f) { Speak3(a, kMorning, 1, "smile"); return true; }
		if (h >= 19 && h < 23 && Rand01() < 0.4f) { Speak3(a, kEvening, 1, "smile"); return true; }
		if ((r.kisses > 10 || r.gifts > 3 || r.nights > 3) && Rand01() < 0.25f) { Speak3(a, kMemory, 1, "love"); return true; }
		const int tier = Tier(r);
		Speak3(a, tier == 0 ? kNewHappy : tier == 1 ? kSettledHappy : kLongHappy, 1, tier == 0 ? "blush" : "love");
		return true;
	}

	// test only: age the relationship, force her moment, a day passing, a missed wish, a gift
	void BondDebug(RE::Actor* a, const std::string& cmd)
	{
		if (!a) return;
		Rel& r = GetRel(a);
		if (cmd.starts_with("age ")) { r.partnerSince = Now() - std::stod(cmd.substr(4)); r.annivDone = 0; r.lastLife = -99; }
		else if (cmd == "moment") { r.lastLife = -99; BondMoment(a, r); }
		else if (cmd.starts_with("wear ")) {   // test only (never saved): put on a piece
			auto p = RE::PlayerCharacter::GetSingleton();
			auto o = RE::TESForm::LookupByID<RE::TESObjectARMO>(static_cast<RE::FormID>(std::stoul(cmd.substr(5), nullptr, 16)));
			if (p && o) {
				// on the game's main thread, at once and forced - from the script thread the game drops it again
				// like a player does it: into the pack first, a moment later a plain equip
				SKSE::GetTaskInterface()->AddTask([p, o] { if (p->GetItemCount(o) == 0) p->AddObjectToContainer(o, nullptr, 1, nullptr); });
				std::this_thread::sleep_for(std::chrono::milliseconds(400));
				SKSE::GetTaskInterface()->AddTask([p, o] {
					RE::ActorEquipManager::GetSingleton()->EquipObject(p, o);
					spdlog::info("TEST wear {} ({}) worn now {}", o->GetName(), FitKey(o), p->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody) == o);
					std::vector<std::pair<std::string, int>> mp;
					const float m = Menace(&mp);
					std::string ms;
					for (auto& [k, v] : mp) ms += k + " " + std::to_string(v) + ", ";
					std::string style;
					ArmorStyle(&style);
					const auto pl = Look(o);
					spdlog::info("TEST wear look: charm {:.0f} outfit {:+d} | menace {:.0f} ({}) | style '{}' | piece attr {} fear {} reveal {} ({}) | revealing {}", Charm(), OutfitAttraction(), m, ms, style, pl.attr, pl.fear, pl.reveal, pl.why, Revealing());
				});
				// who takes it off again? watch for three seconds
				std::thread([o] {
					std::this_thread::sleep_for(std::chrono::milliseconds(800));
					auto done = std::make_shared<std::atomic<bool>>(false);
					for (int i = 1; i <= 30 && !*done; ++i) {
						std::this_thread::sleep_for(std::chrono::milliseconds(100));
						SKSE::GetTaskInterface()->AddTask([o, i, done] {
							auto p = RE::PlayerCharacter::GetSingleton();
							if (!*done && p && p->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody) != o) {
								*done = true;
								spdlog::info("TEST wear: {} was taken off again after {} ms (still in inventory {})", o->GetName(), i * 100, p->GetItemCount(o));
							}
						});
					}
				}).detach();
			}
		}
		else if (cmd == "draw" || cmd == "sheathe") { if (auto p = RE::PlayerCharacter::GetSingleton()) p->DrawWeaponMagicHands(cmd == "draw"); }
		else if (cmd == "hair") { r.lastHair = 2; r.lastLife = -99; BondMoment(a, r); }
		else if (cmd == "menace") {
			std::vector<std::pair<std::string, int>> mp;
			const float m = Menace(&mp);
			std::string ms;
			for (auto& [k, v] : mp) ms += k + " " + std::to_string(v) + ", ";
			spdlog::info("TEST presence: menace {:.0f} ({}) helmet {} | {} takes it {:+.2f}, effect now {:+.1f} | style {} '{}' effect {:+.1f} | skin {} taste {:+.2f} effect {:+.1f} | attraction {:.0f}",
				m, ms, HelmetOn(), Name(a), MenaceTaste(GetTraits(a).pers), MenaceEffect(a, &r), ArmorStyle(), StyleOpinion(a), StyleEffect(a, &r), Revealing(), RevealTaste(a), RevealEffect(a, &r), Attraction(a));
			std::vector<std::pair<std::string, int>> cp;
			const float c = Charm(&cp);
			std::string cs;
			for (auto& [k, v] : cp) cs += k + " " + std::to_string(v) + ", ";
			spdlog::info("TEST presence: charm {:.0f} ({}) dirt tier {} bloody {}", c, cs, DirtTier(RE::PlayerCharacter::GetSingleton()), Bloody(RE::PlayerCharacter::GetSingleton()));
		}
		else if (cmd == "wish") { r.wishKind = 0; r.lastWish = -99; r.annivDone = static_cast<int>((Now() - r.partnerSince) / 30.0); BondMoment(a, r); }
		else if (cmd == "miss") { r.wishUntil = Now() - 0.5; BondDaily(a, r, 0.0, Now()); r.lastLife = -99; BondMoment(a, r); }
		else if (cmd.starts_with("away ")) { BondDaily(a, r, std::stod(cmd.substr(5)), Now()); }
		else if (cmd == "gift") { BondGift(a, r, r.wishKind == 1 ? r.wishCat : GetTraits(a).likes, true); }
		else if (cmd == "household") { r.mealDay = -1; r.lastIncome = -99; r.annivDone = static_cast<int>((Now() - r.partnerSince) / 30.0); r.lastLife = -99; BondMoment(a, r); }
		else if (cmd == "rested") BondRested();
		else if (cmd == "evaluate") { a->EvaluatePackage(); return; }
		else if (cmd == "hit") { const RE::FormID hid = a->GetFormID(); SKSE::GetTaskInterface()->AddTask([hid] { OnPlayerHit(hid); }); return; }
		else if (cmd == "life") {
			auto dh = RE::TESDataHandler::GetSingleton();
			auto pk = a->GetCurrentPackage();
			std::string d;
			for (int k = 0; k < 3 && r.resSlot >= 0; ++k)
				if (auto m = dh->LookupForm<RE::TESObjectREFR>(0x910 + r.resSlot * 4 + k, "Herzensband.esp"))
					d += fmt::format(" {}:{:.0f}", k == 0 ? "house" : k == 1 ? "bed" : "kitchen", m->GetParentCell() == a->GetParentCell() ? m->GetPosition().GetDistance(a->GetPosition()) : -1.0f);
			d += " | conditions";   // which home package would she take: sleep, morning kitchen, evening kitchen, house
			for (int k = 0; k < 4 && r.resSlot >= 0; ++k)
				if (auto hp = dh->LookupForm<RE::TESPackage>(0x930 + r.resSlot * 4 + k, "Herzensband.esp"))
					d += fmt::format(" {}:{}", k == 0 ? "sleep" : k == 1 ? "morning" : k == 2 ? "evening" : "house", hp->packConditions.IsTrue(a, a) ? "yes" : "no");
			auto pl = RE::PlayerCharacter::GetSingleton();
			auto ac = a->GetParentCell();
			spdlog::info("TEST life {}: state {} slot {} setup {} job {} work {} | package {} type {} | hour {:.2f} | in '{}' {:.0f} from you | distance to{}", Name(a), r.lifeState, r.resSlot, r.homeSetup, r.keepsJob, r.workplace,
				pk ? fmt::format("{:08X}", pk->GetFormID()) : "none", pk ? static_cast<int>(pk->packData.packType.get()) : -1, Hour(),
				ac && ac->GetFullName() ? ac->GetFullName() : "?", pl ? a->GetPosition().GetDistance(pl->GetPosition()) : -1.0f, d);
			return;
		}
		else if (cmd == "look") {   // test camera: you turn to look at her, like a player would
			if (auto p = RE::PlayerCharacter::GetSingleton()) {
				const auto d = a->GetPosition() - p->GetPosition();
				p->SetHeading(std::atan2(d.x, d.y));
			}
		}
		else if (cmd == "goto") { if (auto p = RE::PlayerCharacter::GetSingleton()) p->MoveTo(a); }
		else if (cmd.starts_with("hour ")) {
			// move the clock forward like waiting would: hour and days passed together
			if (auto cal = RE::Calendar::GetSingleton(); cal && cal->gameHour && cal->gameDaysPassed) {
				float want = std::stof(cmd.substr(5));
				float delta = want - cal->gameHour->value;
				if (delta < 0) delta += 24.0f;
				cal->gameHour->value = want;
				cal->gameDaysPassed->value += delta / 24.0f;
			}
		}
		else if (cmd == "where") {
			auto p = RE::PlayerCharacter::GetSingleton();
			auto pc = p ? p->GetParentCell() : nullptr;
			auto ac = a->GetParentCell();
			// facing: 0 = she looks straight at you, 180 = her back is to you
			float facing = -1.0f;
			if (p) {
				const auto d = p->GetPosition() - a->GetPosition();
				float diff = std::atan2(d.x, d.y) - a->GetAngleZ();
				while (diff > 3.14159265f) diff -= 6.2831853f;
				while (diff < -3.14159265f) diff += 6.2831853f;
				facing = std::fabs(diff) * 57.29578f;
			}
			spdlog::info("TEST where: player in '{}' ({:08X}), {} in '{}' ({:08X}), distance {:.0f}, hour {:.2f}, facing {:.0f}, locked {}",
				pc ? pc->GetFullName() : "?", pc ? pc->GetFormID() : 0, Name(a), ac ? ac->GetFullName() : "?", ac ? ac->GetFormID() : 0,
				p ? a->GetPosition().GetDistance(p->GetPosition()) : -1.0f, Hour(), facing, g_lockedId.load() == a->GetFormID());
			return;
		}
		spdlog::info("TEST bond {} '{}': stage {} aff {:.1f} content {:.1f} days {:.1f} wish {} cat {} until {:.1f} anniv {} annivDay {:.1f} neglected {}",
			Name(a), cmd, r.stage, r.aff, r.content, r.partnerSince < -1e8 ? -1.0 : Now() - r.partnerSince, r.wishKind, r.wishCat,
			r.wishUntil, r.annivDone, r.annivDay, r.neglected);
	}

	// for her page: "together for 23 days", contentment, current wish
	std::string BondJson(const Rel& r)
	{
		if (r.stage < kPartner || r.partnerSince < -1e8) return "";
		const int days = static_cast<int>(DaysTogether(r));
		const char* wish = r.wishKind == kWishGift ? CatName(r.wishCat) : r.wishKind == kWishDinner ? "a dinner together" :
		                   r.wishKind == kWishTime ? "time with you" : r.wishKind == kWishNight ? "a night together" : "";
		std::string w = r.wishKind == kWishGift ? Tf("a gift: {0}", { wish }) : wish;
		return ",\"content\":" + std::to_string(static_cast<int>(r.content)) + ",\"days\":" + std::to_string(days) +
		       ",\"wish\":\"" + w + "\"";
	}
}
