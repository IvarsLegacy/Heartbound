// Herzensband - the famous women of Skyrim: fixed personalities, favourite gifts and their own words.
#include "HB.h"

namespace HB
{
	namespace
	{
		// likes/dislikes: 0 jewelry, 1 flowers, 2 food, 3 books, 4 weapons, 5 clothing, 6 potions
		const SpecialProfile kProfiles[] = {
			{ 0x1326A, "Elisif the Fair", kRomantic, 0, 4, 45, 1, false,
				"The court has been so dull without you. I'm glad you're back - truly.",
				"I am a queen. I am supposed to think of Skyrim first. But lately... lately I only think of you.",
				"The palace is so empty at night. My chambers are in the east wing. Come to me - when the court is asleep." },
			{ 0x13BAB, "Ysolda", kPlayful, 2, 4, 60, 1, false,
				"There you are! I had a whole list of things to tell you - and now I've forgotten all of them.",
				"I keep making excuses to walk past wherever you are. I think you've noticed. I love you, you know.",
				nullptr },
			{ 0x1347B, "Camilla Valerius", kRomantic, 3, 4, 40, 0, false,
				"You came back! Lucan will pretend he didn't notice, but I did.",
				"I used to dream of a hero who would sweep me off my feet. I didn't think the hero would be you.",
				nullptr },
			{ 0x13BB9, "Adrianne Avenicci", kPassionate, 4, 1, 75, 1, false,
				"Look who finally remembered the way to Warmaiden's. I was starting to think you'd found another smith.",
				"I'm married. I know. And still I can't stop thinking about you. What are we going to do?",
				"Ulfberth sleeps like a stone after supper. The forge stays warm all night, if you understand me." },
			{ 0x1336B, "Mjoll the Lioness", kProud, 4, 1, 55, 1, false,
				"Ha! Still in one piece. Good - I'd hate to have to avenge you.",
				"I've fought trolls and Falmer and worse, and none of them scared me like this. I love you. There. Said it.",
				nullptr },
			{ 0xC19A3, "Sapphire", kBold, 0, 3, 80, 1, true,
				"Missed me? Don't answer. I can see it on your face.",
				"I don't do feelings. I don't. But you... you got under my skin, and I can't get you out.",
				"Tonight. My bed, down in the Cistern. Find your way in - you're a thief, aren't you?" },
			{ 0x13BA2, "Saadia", kShy, 5, 4, 50, 1, false,
				"You're back. Good. Whiterun feels... safer when you're here.",
				"I have run from so much in my life. I don't want to run from this. From you.",
				nullptr },
			{ 0x1406B, "Muiri", kInfatuated, 1, 4, 55, 1, false,
				"You came back. You always come back for me, don't you?",
				"You helped me when no one else would. I think I fell for you right then. I still do. Every day.",
				nullptr },
			{ 0x918E2, "Uthgerd the Unbroken", kDomineering, 4, 1, 60, 1, false,
				"Back from the road? You look like you won. Good.",
				"I've never lost a fight. But I lost this one. To you. Don't make me regret it.",
				nullptr },
			{ 0x1A6D7, "Ria", kPlayful, 6, 3, 65, 1, false,
				"Shield-sister! Tell me everything - every fight, every scar.",
				"The others tease me, you know. Because I can't stop looking at you. I don't care anymore.",
				nullptr },
			{ 0x1B07F, "Karliah", kShy, 3, 5, 40, 1, false,
				"You walk in the shadows so quietly. And still I always know when you're near.",
				"I thought my heart died with Gallus. You proved me wrong.",
				nullptr },
			{ 0x13478, "Delphine", kProud, 4, 1, 50, 1, false,
				"You're alive. Good. Don't make a habit of disappearing.",
				"I've kept secrets my whole life. This is the one I can't keep any longer: I care for you. Too much.",
				nullptr },
			{ 0x13346, "Aerin", kDevoted, 1, 4, 35, 1, false,
				"It's good to see you safe. Riften is a darker place without you.",
				"Every day I wait for you to walk through that door. I think that means I love you.",
				nullptr },
			{ 0x132AB, "Taarie", kPlayful, 5, 4, 55, 1, false,
				"Darling! You simply must tell me who made that outfit - and then let me make you a better one.",
				"Elisif may be the queen of Solitude, but you are the queen of my thoughts.",
				nullptr },
		};
	}

	RE::TESNPC* Spouse(RE::Actor* a, RE::Actor** nearby)
	{
		if (nearby) *nearby = nullptr;
		auto npc = a ? a->GetActorBase() : nullptr;
		if (!npc || !npc->relationships) return nullptr;
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto pcBase = pc ? pc->GetActorBase() : nullptr;
		for (auto rel : *npc->relationships) {
			if (!rel || !rel->assocType || rel->assocType->GetFormID() != 0x000142CA) continue;   // association "Spouse"
			auto other = rel->npc1 == npc ? rel->npc2 : rel->npc1;
			if (!other || other == pcBase) continue;
			if (nearby) {
				if (auto pl = RE::ProcessLists::GetSingleton()) {
					for (auto& h : pl->highActorHandles) {
						auto ap = h.get();
						auto s = ap.get();
						if (s && s->GetActorBase() == other && !s->IsDead() && s->GetPosition().GetDistance(a->GetPosition()) < 2500.0f) { *nearby = s; break; }
					}
				}
			}
			return other;
		}
		return nullptr;
	}


	const SpecialProfile* FindSpecial(RE::Actor* a)
	{
		if (!a) return nullptr;
		auto base = a->GetActorBase();
		if (!base) return nullptr;
		const RE::FormID id = base->GetFormID();
		for (const auto& p : kProfiles)
			if (p.base == id) return &p;
		return FindDropProfile(id);   // (1.2.5) a profile another mod brings
	}
}
