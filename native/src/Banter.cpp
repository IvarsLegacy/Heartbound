// Herzensband (1.4) - banter: your partners talk to you on their own now and then (on the road, at night, in the rain,
// in town, at the inn, at home, in a ruin, after a fight), and two of your partners close to each other talk among themselves.
// Nexus wish: "banter between lovers / spouses". Every line is spoken by Heartbound's women's voices; other voices show the text.
// Lines carry no names or placeholders: they are recorded once per voice, keyed by the text itself.
#include "HB.h"

#include <chrono>
#include <deque>

namespace HB::AI
{
	namespace
	{
		using Pool = std::vector<const char*>;

		// ------------------------------------------------------------ to you
		const Pool kRoad = {
			"Just you, me, and the open road. I could get used to this.",
			"Do you ever know where we're going, or do you just pick a direction?",
			"My feet hurt. Don't tell anyone I said that.",
			"Look at that view. Almost as good as the company.",
			"If we see another bear, you're carrying me.",
			"I used to think adventures were something for bards' songs. Then I met you.",
			"Walk a little slower. I like having you next to me.",
			"Every road with you ends somewhere I'd never have gone alone.",
			"You hum when you think no one's listening. I like it.",
			"Remind me why we didn't take the carriage?",
			"The mountains always look closer than they are.",
			"Stay close. Skyrim has teeth." };
		const Pool kNight = {
			"Look up. Have you ever seen so many stars?",
			"The night's cold. You're not. Come here.",
			"Both moons are out tonight. My mother always said that brings luck to lovers.",
			"I'm not scared of the dark. I just like holding your hand in it.",
			"We should make camp soon. Somewhere with a fire... and you.",
			"The lights in the sky are dancing again. Stay a moment and watch them with me." };
		const Pool kRain = {
			"Wonderful. Wet boots, wet hair, wet everything.",
			"Rain doesn't bother me. Not with you here.",
			"Let's find a roof. Or don't - kissing in the rain has its charm.",
			"I can't feel my fingers. Hold them for me?" };
		const Pool kSnow = {
			"Snow again. Skyrim never runs out of it.",
			"Your nose is red. It's adorable.",
			"Stand closer. I'm stealing your warmth, and I'm not sorry.",
			"Fresh snow, and no footprints in it but ours." };
		const Pool kTown = {
			"Everyone's staring. Let them - I'm with you.",
			"Let's not get caught up in anyone's troubles today. Just one day.",
			"If you start helping every stranger with a lost goat, I'm going to the inn without you.",
			"I wonder what they say about us when we've passed.",
			"The smell of fresh bread... We could stop. Just for a moment.",
			"Keep an eye on your coin purse. I'll keep an eye on you.",
			"Somebody here owes you a favour, I'm sure of it. Somebody always does." };
		const Pool kInn = {
			"A warm fire, a cold mead, and you. That's all I need.",
			"That bard plays the same three songs every time. I still like them with you here.",
			"Let's stay a while. The road can wait until morning.",
			"Buy me a drink? I'll make it worth your while... with my company.",
			"Don't look now, but the innkeeper keeps smiling at you. Should I be worried?",
			"Sweetrolls. Two. Don't argue." };
		const Pool kHome = {
			"It's good to be home. Our home.",
			"I tidied up a little. Don't look in the chest by the bed.",
			"Sit with me by the fire for a while. The world can manage without you for one evening.",
			"I love the quiet here. Just us, and nobody wanting anything from you.",
			"Shall I cook tonight, or are you feeling brave?",
			"This place feels empty when you're gone. Now it doesn't.",
			"We should get a cat. Or a dog. Or both. Think about it.",
			"Take your boots off. You're tracking half the hold across the floor." };
		const Pool kDungeon = {
			"I don't like this place. Stay where I can see you.",
			"Something's watching us. I can feel it.",
			"If this is your idea of a romantic outing, we need to talk.",
			"Dead things should stay dead. Somebody tell them.",
			"Watch your step - and the pressure plates. Especially the pressure plates.",
			"How deep does this go? Never mind. Don't answer that.",
			"Next time, let's pick a ruin with fewer spiders.",
			"Whatever we find down here, we split it. Except the jewellery - that's mine." };
		const Pool kFight = {
			"Are you hurt? Let me look at you.",
			"That was close. Too close.",
			"You fight like a storm. Remind me never to make you angry.",
			"Is that your blood or theirs? ...Good. Theirs.",
			"My heart's still pounding. And not only from the fight.",
			"We make a good team, you and I.",
			"Next time, wait for me before you charge in.",
			"Still standing. Both of us. That's what counts." };
		const Pool kSpouse = {
			"Sometimes I still can't believe we're married.",
			"Every morning I wake up and remember I'm yours. It's a good way to start a day.",
			"When we're old and grey, I'll still follow you into every ruin. Slower, though.",
			"Have I told you today that I'm glad I married you?",
			"Our vows were the best words I ever said.",
			"I'd marry you again. Every day, if the priests would let me." };
		const Pool kEngagedSay = {
			"I keep picturing the wedding. Flowers, the temple... you.",
			"Have you thought about when? The wedding, I mean.",
			"Engaged. To you. I still have to say it out loud sometimes." };
		const Pool kFond = {
			"I was just thinking about you. Even though you're right here.",
			"You're quiet today. What are you thinking about?",
			"Thank you. For all of it. I don't say it enough.",
			"You have a way of making every ordinary day feel like an adventure.",
			"Hold my hand for a bit? No reason.",
			"Whatever happens out there, I'm with you.",
			"I like who I am when I'm with you.",
			"Did you know you smile with your eyes? Well. Now you do." };
		const Pool kUnhappy = {
			"We hardly talk anymore. Have you noticed?",
			"Sometimes I feel like just another face in your travels.",
			"Do you still think about us? About me?",
			"I miss the way things were in the beginning.",
			"Never mind. It's nothing. ...It's not nothing." };

		// ------------------------------------------------------------ between two of your partners
		struct Exchange { const char* l[3]; };   // first speaker, second speaker, first speaker again (or nullptr)
		const std::vector<Exchange> kFriendly = {
			{ { "So. How did you end up with this one?", "Same as you, I expect. I didn't stand a chance.", nullptr } },
			{ { "Does the snoring keep you up too?", "Every night. I've started sleeping with wax in my ears.", nullptr } },
			{ { "If anything happens out there, we look after each other. Agreed?", "Agreed. Someone has to keep them alive.", nullptr } },
			{ { "I'm making stew tonight. Will you help?", "Only if I get to pick the spices.", "Fine. But no frost salts this time." } },
			{ { "I used to think I'd mind sharing.", "And now?", "Now I'm just glad there's someone to complain to." } },
			{ { "Did you see the look on that bandit's face?", "Priceless. We should fight side by side more often.", nullptr } },
			{ { "I never expected to find a friend in all this.", "Neither did I. Life is strange like that.", nullptr } },
			{ { "Tell me, has our wanderer ever stayed in one place for long?", "Not once. I've stopped unpacking.", nullptr } } };
		const std::vector<Exchange> kRival = {
			{ { "Still here, I see.", "Still here. Get used to it.", nullptr } },
			{ { "Don't stand so close. People will think we're friends.", "Nobody would ever think that.", nullptr } },
			{ { "I was here first, you know.", "And yet here I am. Funny how that works.", nullptr } },
			{ { "You're in my spot.", "Your spot? I don't see your name on it.", "Give it time." } },
			{ { "I know what you're doing.", "Being charming? It comes naturally.", nullptr } },
			{ { "Some of us were chosen for good reasons.", "And some of us for the better ones.", nullptr } },
			{ { "...You fought well today. Don't let it go to your head.", "Was that a compliment? From you?", "Don't get used to it." } } };

		// ------------------------------------------------------------ state (not saved: a fresh start after loading is fine)
		struct Line { RE::FormID who; std::string text; int kind; double at; RE::FormID other; };

		// (1.4) Skyrim's own lines for voices Heartbound has no recording for (men, mostly): follower remarks in ruins,
		// caves, mines and forts, the engaged and the spouse lines, a few for the road. Only names and texts - the sound
		// is the player's own (tools/vanilla_banter.py).
		struct GameLine { RE::FormID voice; const char* folder; const char* what; const char* file; const char* text; float secs; const char* mouth; };
		constexpr GameLine kGame[] = {
#include "VanillaBanter.inc"
		};
		std::deque<Line> g_queue;                                // the rest of an exchange, line by line
		double g_next = 0, g_nextPair = 0;                       // real seconds
		double g_combatEnd = -1e9;
		bool g_wasCombat = false, g_fightSaid = true;
		std::vector<RE::FormID> g_mates;                         // partners who fought at your side
		std::unordered_map<RE::FormID, double> g_last;           // each partner, real seconds
		std::deque<std::string> g_recent;                        // the last lines heard: none again soon

		double RealNow()
		{
			using namespace std::chrono;
			return duration<double>(steady_clock::now().time_since_epoch()).count();
		}

		RE::PlayerCharacter* P() { return RE::PlayerCharacter::GetSingleton(); }

		// seconds between two remarks (and between two exchanges)
		double Gap(bool pair)
		{
			const int f = Cfg("banter");
			const double base = f == 1 ? 900.0 : f == 3 ? 240.0 : 480.0;
			return (pair ? base * 1.8 : base) * (0.7 + Rand01() * 0.6);
		}

		const char* Fresh(const Pool& pool)
		{
			const char* pick = pool[static_cast<size_t>(Rand01() * pool.size()) % pool.size()];
			for (int i = 0; i < 8 && std::ranges::find(g_recent, std::string(pick)) != g_recent.end(); ++i)
				pick = pool[static_cast<size_t>(Rand01() * pool.size()) % pool.size()];
			g_recent.push_back(pick);
			if (g_recent.size() > 40) g_recent.pop_front();
			return pick;
		}

		bool LocHas(RE::BGSLocation* loc, std::initializer_list<const char*> kws)
		{
			for (; loc; loc = loc->parentLoc)
				for (auto kw : kws)
					if (loc->HasKeywordString(kw)) return true;
			return false;
		}

		// a partner who may talk now: together, in a good mood with you, and not busy with anything else
		bool Talker(RE::Actor* a, Rel*& out, float maxDist)
		{
			out = nullptr;
			auto p = P();
			if (!a || a == p || !ActorFreePub(a, true) || a->GetParentCell() != p->GetParentCell()) return false;
			if (a->GetPosition().GetDistance(p->GetPosition()) > maxDist) return false;
			Rel* r = FindRel(a->GetFormID());
			if (!r || r->stage < kPartner || r->heartbroken || r->movedOn || r->fear >= 40.0f || r->jeal >= 60.0f) return false;
			if (Speaking(a)) return false;
			out = r;
			return true;
		}

		// spoken and shown - from a little further away than a question (she says it while walking beside you)
		double Say(RE::Actor* a, const std::string& text, int kind, RE::Actor* lookAt)
		{
			if (lookAt == P()) SendEvent("HB_Initiative", "look_at", 5.0f, a);
			const float secs = Cfg("voice") ? Speak(a, Persona(a, text)) : 0.0f;
			if (Cfg("quotes")) Toast(Name(a) + ": “" + Fill(text, a) + "”", kind);
			spdlog::info("banter: {} says \"{}\" ({:.1f} s)", Name(a), text, secs);
			// the next line waits until this one is over; a line without a recording is read for its length
			return secs > 0.0f ? secs + 0.7 : 2.0 + 0.055 * static_cast<double>(text.size());
		}

		// a line of Skyrim's own for {him} here and now - or none (then {he} says Heartbound's line as text)
		const GameLine* GameLineFor(RE::Actor* a, const Rel& r)
		{
			auto npc = a->GetActorBase();
			auto vt = npc ? npc->GetVoiceType() : nullptr;
			if (!vt) return nullptr;
			auto p = P();
			auto cell = p->GetParentCell();
			const bool interior = cell && cell->IsInteriorCell();
			auto loc = p->GetCurrentLocation();
			std::vector<const GameLine*> place, bond, road;
			for (auto& g : kGame) {
				if (g.voice != vt->GetFormID() || std::ranges::find(g_recent, std::string(g.text)) != g_recent.end()) continue;
				const std::string_view what = g.what;
				if (what.starts_with("kw:")) {
					auto kw = RE::TESForm::LookupByID<RE::BGSKeyword>(static_cast<RE::FormID>(std::strtoul(g.what + 3, nullptr, 16)));
					if (!interior || !kw) continue;
					for (auto l = loc; l; l = l->parentLoc)
						if (l->HasKeyword(kw)) { place.push_back(&g); break; }
				} else if ((what == "engaged" && r.stage == kEngaged) || (what == "spouse" && r.stage == kMarried)) bond.push_back(&g);
				else if (what == "follow" && !interior) road.push_back(&g);
			}
			auto any = [](const std::vector<const GameLine*>& v) { return v[static_cast<size_t>(Rand01() * v.size()) % v.size()]; };
			if (!place.empty() && Rand01() < 0.8f) return any(place);
			if (!bond.empty() && Rand01() < 0.35f) return any(bond);
			if (!road.empty() && Rand01() < 0.3f) return any(road);
			return nullptr;
		}

		double SayGame(RE::Actor* a, const GameLine& g)
		{
			SendEvent("HB_Initiative", "look_at", 5.0f, a);
			const float secs = SpeakGame(a, g.folder, g.file, g.secs, g.mouth);
			if (Cfg("quotes")) Toast(Name(a) + ": “" + Fill(g.text, a) + "”", 5);
			spdlog::info("banter: {} says Skyrim's line \"{}\" ({}, {:.1f} s)", Name(a), g.text, g.file, secs);
			g_recent.push_back(g.text);
			if (g_recent.size() > 40) g_recent.pop_front();
			return secs + 0.7;
		}

		const Pool& PlacePool(RE::Actor* a)
		{
			auto p = P();
			auto cell = p->GetParentCell();
			const bool interior = cell && cell->IsInteriorCell();
			auto loc = p->GetCurrentLocation();
			if (cell && IsPlayerHome(cell)) return kHome;
			if (LocHas(loc, { "LocTypeInn" }) && interior) return kInn;
			if (interior && LocHas(loc, { "LocTypeDungeon", "LocTypeDraugrCrypt", "LocTypeAnimalDen", "LocTypeBanditCamp", "LocTypeDwarvenAutomatons", "LocTypeFalmerHive", "LocTypeVampireLair", "LocTypeClearable" }))
				return kDungeon;
			if (LocHas(loc, { "LocTypeCity", "LocTypeTown", "LocTypeSettlement", "LocTypeHabitation" })) return kTown;
			if (!interior) {
				auto sky = RE::Sky::GetSingleton();
				auto w = sky ? sky->currentWeather : nullptr;
				if (w && w->data.flags.any(RE::TESWeather::WeatherDataFlag::kSnow)) return kSnow;
				if (w && w->data.flags.any(RE::TESWeather::WeatherDataFlag::kRainy)) return kRain;
				const float h = Hour();
				if (h >= 21.0f || h < 5.0f) return kNight;
				return kRoad;
			}
			(void)a;
			return kFond;
		}

		// what {he} says to you now: the moment first, then what you are to each other
		const Pool& RemarkPool(RE::Actor* a, const Rel& r, int& kind)
		{
			kind = 1;
			if (r.content < 40.0f) { kind = 2; return kUnhappy; }
			const float roll = Rand01();
			if (r.stage == kMarried && roll < 0.2f) return kSpouse;
			if (r.stage == kEngaged && roll < 0.2f) return kEngagedSay;
			if (roll < 0.35f) return kFond;
			kind = 5;
			return PlacePool(a);
		}

		bool Remark(double rn)
		{
			auto p = P();
			const bool afterFight = !g_fightSaid && rn - g_combatEnd > 4.0 && rn - g_combatEnd < 40.0;
			if (!afterFight && rn < g_next) return false;
			RE::Actor* best = nullptr;
			Rel* bestRel = nullptr;
			double oldest = 1e18;
			for (auto a : NearbyActors(600.0f)) {
				Rel* r = nullptr;
				if (!Talker(a, r, 450.0f)) continue;
				if (afterFight && std::ranges::find(g_mates, a->GetFormID()) == g_mates.end()) continue;
				if (afterFight && Now() - r->lastWorry < 0.03) continue;   // {he} is already asking whether you are hurt
				const double last = g_last.contains(a->GetFormID()) ? g_last[a->GetFormID()] : 0.0;
				if (last < oldest) { oldest = last; best = a; bestRel = r; }   // whoever has been quiet longest
			}
			if (afterFight) g_fightSaid = true;
			if (!best) { if (!afterFight) g_next = rn + 30.0; return false; }
			if (afterFight && Rand01() > 0.6f) return false;
			int kind = 1;
			const Pool& pool = afterFight ? kFight : RemarkPool(best, *bestRel, kind);
			const char* line = Fresh(pool);
			// (1.4) no recording of it in {his} voice: one of Skyrim's own lines that fits, if Skyrim has one
			const GameLine* g = !afterFight && kind != 2 && Cfg("voice") && !HasRecording(best, line) ? GameLineFor(best, *bestRel) : nullptr;
			if (g) SayGame(best, *g);
			else Say(best, line, afterFight ? 1 : kind, p);
			g_last[best->GetFormID()] = rn;
			g_next = rn + Gap(false);
			return true;
		}

		bool Pair(double rn)
		{
			if (rn < g_nextPair) return false;
			std::vector<std::pair<RE::Actor*, Rel*>> here;
			for (auto a : NearbyActors(1000.0f)) {
				Rel* r = nullptr;
				if (Talker(a, r, 900.0f)) here.push_back({ a, r });
			}
			for (size_t i = 0; i < here.size(); ++i)
				for (size_t j = i + 1; j < here.size(); ++j) {
					auto [a, ra] = here[i];
					auto [b, rb] = here[j];
					if (a->GetPosition().GetDistance(b->GetPosition()) > 600.0f) continue;
					if (Rand01() < 0.5f) { std::swap(a, b); std::swap(ra, rb); }
					const bool friendly = AcceptsOthers(a, *ra) && AcceptsOthers(b, *rb);
					const auto& set = friendly ? kFriendly : kRival;
					const auto& ex = set[static_cast<size_t>(Rand01() * set.size()) % set.size()];
					const int kind = friendly ? 5 : 3;
					const double t1 = Say(a, ex.l[0], kind, nullptr);
					g_queue.push_back({ b->GetFormID(), ex.l[1], kind, rn + t1, a->GetFormID() });
					if (ex.l[2]) g_queue.push_back({ a->GetFormID(), ex.l[2], kind, 0.0, b->GetFormID() });   // its time: once the reply is said
					g_last[a->GetFormID()] = g_last[b->GetFormID()] = rn;
					g_nextPair = rn + Gap(true);
					g_next = std::max(g_next, rn + 60.0);
					spdlog::info("banter: {} and {} ({})", Name(a), Name(b), friendly ? "friendly" : "rivals");
					return true;
				}
			g_nextPair = rn + 20.0;
			return false;
		}
	}

	// every second, before the busy check: who fought at your side, when the fight ended
	void BanterWatch()
	{
		auto p = P();
		if (!p) return;
		const bool combat = p->IsInCombat();
		if (combat) {
			if (!g_wasCombat) g_mates.clear();
			for (auto a : NearbyActors(2500.0f))
				if (a->IsInCombat()) {
					Rel* r = FindRel(a->GetFormID());
					if (r && r->stage >= kPartner && std::ranges::find(g_mates, a->GetFormID()) == g_mates.end()) g_mates.push_back(a->GetFormID());
				}
		} else if (g_wasCombat && !g_mates.empty()) {
			g_combatEnd = RealNow();
			g_fightSaid = false;
		}
		g_wasCombat = combat;
	}

	// the rest of an exchange first, then a new remark or a new exchange
	bool BanterTick(double rn)
	{
		if (!g_queue.empty()) {
			auto& l = g_queue.front();
			if (l.at <= 0.0) return true;   // waits for the line before it to be said
			if (rn < l.at) return true;
			auto a = RE::TESForm::LookupByID<RE::Actor>(l.who);
			Rel* r = nullptr;
			const Line line = l;
			g_queue.pop_front();
			if (!Talker(a, r, 1100.0f)) { g_queue.clear(); return false; }   // walked off or got busy: the talk ends there
			const double t = Say(a, line.text, line.kind, nullptr);
			if (!g_queue.empty() && g_queue.front().at <= 0.0) g_queue.front().at = rn + t;
			return true;
		}
		if (!Cfg("banter")) return false;
		if (Remark(rn)) return true;
		return Pair(rn);
	}

	// (test) one remark and one exchange right now, whatever the timers say
	std::string BanterTest(int what)
	{
		const double rn = RealNow();
		if (what == 0) { g_next = 0; return Remark(rn) ? "remark" : "no partner to talk"; }
		g_nextPair = 0;
		return Pair(rn) ? "exchange" : "no two partners close together";
	}
	bool BanterQueued() { return !g_queue.empty(); }

	// (test) Skyrim's own line for {his} voice type (or the first in the table), played with the file ending given
	std::string BanterGameTest(RE::Actor* a, const char* ext)
	{
		auto npc = a ? a->GetActorBase() : nullptr;
		auto vt = npc ? npc->GetVoiceType() : nullptr;
		const GameLine* g = &kGame[0];
		for (auto& x : kGame) if (vt && x.voice == vt->GetFormID()) { g = &x; break; }
		SpeakGame(a, g->folder, g->file, g->secs, g->mouth, ext);
		return std::string(g->folder) + "\\" + g->file + ext;
	}
	size_t BanterGameLines() { return std::size(kGame); }
}
