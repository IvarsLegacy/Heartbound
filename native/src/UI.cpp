// Herzensband - web UI pages (Magelight UI or Prisma UI), prompts, HUD and input (keyboard + gamepad)
#include "HB.h"
#include "UIHost.h"

#include <cmath>
#include <sstream>
#include <thread>
#include <chrono>
#include <algorithm>

namespace HB::UI
{
	void BlockActivate(bool block);
	std::atomic<bool> inScene{ false };

	namespace
	{
		UiHost host;
		UiHost* prisma = nullptr;   // the active host (name kept: every call below reads as before)
		PrismaView menuView = 0, promptView = 0, hudView = 0;
		bool menuReady = false, promptReady = false, hudReady = false, hudShown = false;
		std::atomic<bool> menuOpen{ false }, promptOpen{ false };
		std::atomic<int> promptGen{ 0 };   // (1.2.2) which question the safety close belongs to
		std::atomic<bool> lastPad{ false };   // (1.1) the player's last input came from a controller: questions show A/X/B, otherwise 1/2/3
		std::string page = "main";
		std::vector<std::string> history;
		RE::FormID person = 0;
		RE::FormID promptActor = 0;
		std::string promptAction;
		std::string pendingGuide;

		RE::PlayerCharacter* P() { return RE::PlayerCharacter::GetSingleton(); }

		// ---------------------------------------------------------- tiny JSON writer
		std::string Esc(const std::string& s)
		{
			std::string o;
			o.reserve(s.size() + 8);
			for (unsigned char c : s) {
				switch (c) {
				case '"': o += "\\\""; break;
				case '\\': o += "\\\\"; break;
				case '\n': o += "\\n"; break;
				case '\r': break;
				case '\t': o += ' '; break;
				default:
					if (c < 0x20) break;
					o += static_cast<char>(c);
				}
			}
			return o;
		}
		std::string Q(const std::string& s) { return "\"" + Esc(s) + "\""; }

		struct Item
		{
			std::string kind;    // header, nav, action, danger, toggle, choice, number, info
			std::string id;      // command sent back
			std::string label;
			std::string hint;
			std::string detail;
			int chance = -2;
			bool disabled = false;
			std::string reason;
			int value = 0, min = 0, max = 0, step = 1;
			std::vector<std::string> options;
			std::string unit;
			std::string key;     // setting key
		};

		std::string ItemJson(const Item& i)
		{
			std::ostringstream o;
			o << "{\"kind\":" << Q(i.kind) << ",\"id\":" << Q(i.id) << ",\"label\":" << Q(i.label) << ",\"hint\":" << Q(i.hint)
			  << ",\"detail\":" << Q(i.detail) << ",\"chance\":" << i.chance << ",\"disabled\":" << (i.disabled ? "true" : "false")
			  << ",\"reason\":" << Q(i.reason) << ",\"value\":" << i.value << ",\"min\":" << i.min << ",\"max\":" << i.max
			  << ",\"step\":" << i.step << ",\"unit\":" << Q(i.unit) << ",\"key\":" << Q(i.key) << ",\"options\":[";
			for (size_t k = 0; k < i.options.size(); ++k) o << (k ? "," : "") << Q(i.options[k]);
			o << "]}";
			return o.str();
		}

		bool Near(RE::Actor* a, float d = 600.0f) { return a && a->Is3DLoaded() && a->GetPosition().GetDistance(P()->GetPosition()) <= d; }

		std::string Hearts(float aff)
		{
			const int full = static_cast<int>(std::lround(aff / 20.0f));
			std::string s;
			for (int i = 0; i < 5; ++i) s += i < full ? "♥" : "♡";
			return s;
		}

		// ---------------------------------------------------------- pages
		std::string PageMain(std::vector<Item>& items)
		{
			std::vector<std::pair<std::string, int>> parts;
			const float charm = Charm(&parts);
			std::ostringstream card;
			card << "{\"type\":\"player\",\"name\":" << Q(Name(P())) << ",\"charm\":" << std::lround(charm) << ",\"parts\":[";
			for (size_t k = 0; k < parts.size(); ++k) card << (k ? "," : "") << "[" << Q(parts[k].first) << "," << parts[k].second << "]";
			std::vector<std::pair<std::string, int>> mparts;
			const float menace = Menace(&mparts);
			card << "],\"menace\":" << std::lround(menace) << ",\"mparts\":[";
			for (size_t k = 0; k < mparts.size(); ++k) card << (k ? "," : "") << "[" << Q(mparts[k].first) << "," << mparts[k].second << "]";
			card << "],\"partners\":" << PartnerCount();
			std::string meet;
			if (g_rdv.active) {
				if (auto a = RE::TESForm::LookupByID<RE::Actor>(g_rdv.actor)) {
					const int h = static_cast<int>(std::lround((g_rdv.start - std::floor(g_rdv.start)) * 24.0)) % 24;
					meet = Name(a) + " · " + (g_rdv.place[0] ? std::string(g_rdv.place) : (g_rdv.type == kRdvHome ? Tf("at {0}'s home", { Name(a) }) : Tr("Meeting place"))) +
					       " · " + std::to_string(h) + ":00";
				}
			}
			card << ",\"meeting\":" << Q(meet) << "}";
			int people = 0;
			for (auto& [id, r] : AllRels())
				if (r->stage >= kAcquaint) ++people;
			items.push_back({ "header", "", "Heartbound" });
			{   // (1.2.6) Nexus wish: Pause right on the first page of H, not only in the MCM - H, Enter, done
				Item it;
				it.kind = "toggle";
				it.key = "paused";
				it.id = "set:paused";
				it.label = "Pause Heartbound";
				it.hint = "On: nobody approaches you, comments or starts anything - for long quest conversations. Your menu still works. Switch it off again afterwards.";
				it.value = Cfg("paused");
				items.push_back(it);
			}
			items.push_back({ "nav", "nav:people", "Your relationships","Everyone who holds a place in your heart.", std::to_string(people) });
			items.push_back({ "nav", "nav:gestures", "Gestures", "Wink, blow a kiss, dance … everyone nearby reacts." });
			items.push_back({ "nav", "nav:outfit", "Your outfit", "How attractive or fearsome each piece you wear looks – set your own values." });
			if (g_rdv.active) items.push_back({ "danger", "act:cancel_date", "Cancel date", "Better to cancel than to stand them up – it still costs some affection." });
			items.push_back({ "header", "", "Mod" });
			items.push_back({ "nav", "nav:settings", "Settings", "Controls, attraction, initiative, jealousy, bed …" });
			items.push_back({ "nav", "nav:help", "Help & controls", "How Heartbound works." });
			return card.str();
		}

		std::string PagePeople(std::vector<Item>& items)
		{
			auto all = AllRels();
			std::ranges::sort(all, [](auto& x, auto& y) { return x.second->stage != y.second->stage ? x.second->stage > y.second->stage : x.second->aff > y.second->aff; });
			items.push_back({ "header", "", "Relationships" });
			int n = 0;
			for (auto& [id, r] : all) {
				if (r->stage < kAcquaint && r->desire < 20) continue;
				auto a = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!a || a->IsDead()) continue;
				Item it{ "nav", "nav:person:" + std::to_string(id), Name(a), "", Tr(StageName(ShownStage(*r), IsFemale(a))) + "  " + Hearts(r->aff) };
				if (Near(a, 2500.0f)) it.hint = Tr("Nearby");
				if (r->jeal >= 50) it.hint += (it.hint.empty() ? "" : " · ") + Tr("jealous");
				if (g_rdv.active && g_rdv.actor == id) it.hint += (it.hint.empty() ? "" : " · ") + Tr("date");
				items.push_back(it);
				++n;
			}
			if (n == 0) items.push_back({ "info", "", "No one yet. Talk to people, pay compliments, give gifts – or wait and see who takes an interest in you." });
			return "{\"type\":\"title\",\"title\":\"Your relationships\",\"subtitle\":\"Sorted by how close you are\"}";
		}

		void AddAction(std::vector<Item>& items, RE::Actor* a, const char* id, const char* label, const char* hint, bool danger = false)
		{
			Item it{ danger ? "danger" : "action", std::string("act:") + id, Fill(label, a), Fill(hint, a) };   // labels say {him} too
			const auto why = Unavailable(a, id);
			it.chance = Cfg("showChances") ? Chance(a, id) : -2;
			if (!why.empty()) { it.disabled = true; it.reason = why; it.chance = -2; }
			if (it.chance >= 100) it.chance = -2;
			items.push_back(it);
		}

		std::string PagePerson(std::vector<Item>& items, RE::Actor* a)
		{
			Rel& r = GetRel(a);
			const auto t = GetTraits(a);
			const bool f = IsFemale(a);
			const bool isNear = Near(a);
			const bool knowsPers = r.aff >= 20 || r.stage >= kFriend;
			std::ostringstream card;
			const bool fm = r.friendMode != 0;   // (1.1) friends: their own levels, a blue badge and a friendship bar
			card << "{\"type\":\"person\",\"name\":" << Q(Name(a)) << ",\"female\":" << (f ? "true" : "false") << ",\"stage\":" << Q(fm ? FriendLevelName(r.fLevel) : StageName(ShownStage(r), f))
				 << (fm ? ",\"friend\":true" : std::string()) << ((fm || (r.fBond >= 1.0f && r.stage < kPartner)) ? ",\"bond\":" + std::to_string(std::lround(r.fBond)) : std::string())
				 << ",\"stageIdx\":" << r.stage << ",\"aff\":" << std::lround(r.aff) << ",\"trust\":" << std::lround(r.trust) << ",\"desire\":" << std::lround(r.desire)
				 << [&] { std::string x; if (const float ar = OslArousal(a); ar >= 0.0f) x += ",\"arousal\":" + std::to_string(std::lround(ar));
				          if (const int h = AgHearts(a); h > 0) x += ",\"hearts\":" + std::to_string(h); return x; }()   // (1.2.7)
				 << ",\"jeal\":" << std::lround(r.jeal) << ",\"fear\":" << std::lround(r.fear) << ",\"attraction\":" << std::lround(Attraction(a)) << ",\"mood\":" << Q(MoodText(a, r))
				 << ",\"moodKey\":" << Q(MoodKey(r)) << ",\"pers\":" << Q(knowsPers ? PersName(t.pers) : "?") << ",\"likes\":" << Q(r.likesKnown ? CatName(t.likes) : "?")
				 << ",\"interested\":" << (InterestAllowed(a) ? "true" : "false") << ",\"poly\":" << ((r.stage >= kPartner && knowsPers) ? (AcceptsOthers(a, r) ? "\"accepts others\"" : "\"wants you all to themselves\"") : "\"\"")
				 << ",\"counts\":[[\"Kisses\"," << r.kisses << "],[\"Hugs\"," << r.hugs << "],[\"Gifts\"," << r.gifts << "],[\"Nights\"," << r.nights << "],[\"Intimate\"," << r.intimate << "],[\"Meetings\"," << r.meetings << "]]"
				 << ",\"near\":" << (isNear ? "true" : "false") << BondJson(r) << "}";

			if (isNear) {
				// you woke her in the night: she reacts - and offers what she feels like
				if (auto st = a->AsActorState(); st && st->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSleeping && r.stage >= kSmitten) {
					static std::unordered_map<RE::FormID, double> woken;
					if (Now() - woken[a->GetFormID()] > 0.05) {
						woken[a->GetFormID()] = Now();
						const bool wants = r.desire >= 50 && InterestAllowed(a);
						Quote(a, wants ? "Mmm… you woke me. Can't sleep? Come here… I'm not tired anymore." : "Hm? …It's the middle of the night, love. Lie down with me.", 1);
						Face(a, wants ? "longing" : "smile", 6);
					}
					items.push_back({ "header", "", "In the night" });
					AddAction(items, a, "bed", "Lie down with {him}", "Cuddle up in {his} bed.");
					if (r.desire >= 30 && InterestAllowed(a)) AddAction(items, a, "intimate", "Make love", "{He}'s awake now - and so are you.");
				}
				items.push_back({ "header", "", "Conversation" });
				AddAction(items, a, "talk", "Chat", "A few kind words – strengthens your bond.");
				AddAction(items, a, "compliment", "Pay a compliment", "Works better with good Speech and a well-groomed look.");
				if (!fm) AddAction(items, a, "flirt", "Flirt", "Kindles desire – if {he} is drawn to you.");
				AddAction(items, a, "gift", "Give a gift", "Give {him} something from your inventory.");
				items.push_back({ "header", "", "Closeness" });
				AddAction(items, a, "hug", "Hug", "A warm embrace.");
				if (!fm) {   // between friends: hugs yes - holding hands, kisses and the like no
					AddAction(items, a, "hands", "Hold hands", "Take {his} hand.");
					AddAction(items, a, "embrace", "Hold close", "A long, tender embrace.");
					AddAction(items, a, "kiss", "Kiss", "A kiss.");
					AddAction(items, a, "carry", "Carry in your arms", "Sweep {him} off {his} feet.");
				}
				if (!fm || r.fwb) {
					AddAction(items, a, "intimate", "Get intimate", "An OStim scene suited to the spot (bed, bench, wall …).");
					AddAction(items, a, "bed", "Go to bed together", "You lie down together in the nearest bed and cuddle.");
				}
				if (auto sp = FindSpecial(a); !fm && sp && sp->invite)
					AddAction(items, a, "whisper", "Whisper in {his} ear", "A few quiet words - perhaps {he} invites you to {his} chambers tonight.");
				AddAction(items, a, "dance", "Ask for a dance", "A waltz, a tango... Needs OBallroom Dancing for OStim Standalone.");
				AddAction(items, a, "dinner", "Dine together", "Share a meal at the inn – {he} sits with you, you eat, talk and laugh.");
				if (!fm) AddAction(items, a, "date", "Ask for a date", "{He} picks the place and time – with a quest marker.");
				if (fm) {
					items.push_back({ "header", "", "Friendship" });
					if (r.fLevel < 3) AddAction(items, a, "fr_best", "Ask to be best friends", "For close friends whose friendship runs deep. How many best friends you may have is a setting.");
					if (r.fLevel >= 3 && !r.fwb) AddAction(items, a, "fr_plus", "Friends with benefits?", "Only between best friends - and only if {he} wants it too. You stay friends.");
					if (r.fwb) AddAction(items, a, "fr_plus_end", "Just friends again", "No more benefits - the friendship stays.");
					AddAction(items, a, "fr_more", "Maybe you're more to me than a friend", "From close friends on. {He} may say yes, need time to think - or say no.");
					AddAction(items, a, "fr_end", "End the friendship", "{He} will be hurt.", true);
				}
				items.push_back({ "header", "", "Relationship" });
				if (!fm && r.stage < kPartner) AddAction(items, a, "fr_offer", "Offer your friendship", "Just friends: no romance between you, a friendship of its own that grows from friend to best friend. {He} has to want it too.");
				if (r.stage == kSmitten) AddAction(items, a, "relationship", "Propose a relationship", "Make it official.");
				if (r.stage == kPartner) AddAction(items, a, "propose", "Propose marriage", "Requires high affection and trust.");
				if (r.stage == kEngaged) {
					AddAction(items, a, "marry_private", "Private ceremony", "Exchange vows right away, quietly.");
					AddAction(items, a, "marry_temple", "Wedding at the Temple of Mara", "The classic wedding in Riften (Amulet of Mara).");
				}
				if (r.jeal >= 10 || Now() - r.lastHurt < 2.0) AddAction(items, a, "apologize", "Apologize", "Can soothe jealousy and hurt feelings.");
				if (r.stage >= kPartner && Cfg("polyMode") == 1 && !AcceptsOthers(a, r)) AddAction(items, a, "poly_talk", "Talk about other partners", "Perhaps {he} will accept it.");
				if (r.stage >= kPartner) AddAction(items, a, "breakup", "End the relationship", "This will hurt.", true);
				// life together: follow me, live with me, show her the house
				items.push_back({ "header", "", "Together" });
				auto pc = RE::PlayerCharacter::GetSingleton()->GetParentCell();
				const bool atHomeSetup = r.homeSetup == 1 && pc && pc->GetFormID() == r.homeCell;
				if (r.lifeState == 1 || r.lifeState == 2 || r.outWithYou) AddAction(items, a, "life_unfollow", r.outWithYou ? "Go home now" : r.lifeState == 2 && r.homeSetup == 0 ? "Not now - go back" : "You can go now", "{He} stops following you.");
				else AddAction(items, a, "life_follow", "Follow me", "Anyone may come along - {he} decides. {He} won't become a follower.");
				if (r.lifeState < 2 && (r.stage >= kSmitten || fm)) {
					if (fm) AddAction(items, a, "life_movein", "Move in with me (as friends)", "From close friends on. {He} moves into your house with {his} own daily routine - and needs a bed of {his} own.");
					else AddAction(items, a, "life_movein", "Live with me", "{He} moves into your house - with {his} own daily routine there.");
				}
				if (r.lifeState == 2 && r.homeSetup == 0 && pc && pc->IsInteriorCell()) AddAction(items, a, "life_home_here", "This is your home now", "The house you're standing in. {He} will ask where you sleep and where the kitchen is.");
				if (atHomeSetup) {
					if (fm) AddAction(items, a, "life_home_bed", "Here is your bed", "Stand at the bed that will be {his} own - not the one you share with a partner.");
					else AddAction(items, a, "life_home_bed", "Here is our bed", "Stand at the bed you want to share.");
					AddAction(items, a, "life_home_kitchen", "Here is the kitchen", "Stand at the cooking pot or hearth.");
					AddAction(items, a, "life_home_done", "That's everything", "{He} settles in. Anything you didn't show {him}, {he} finds {himself}.");
				}
				if (r.lifeState == 3) {
					for (auto& w : Workplaces()) {
						if (r.workplace == w.hash) AddAction(items, a, "life_quitwork", Tf("Stop working at {0}", { w.name }).c_str(), "{He} stays home instead.");
						else AddAction(items, a, ("life_work:" + std::to_string(w.hash)).c_str(), Tf("Work at {0}", { w.name }).c_str(), Tf("{0} to {1} o'clock, then home.", { std::to_string(static_cast<int>(w.from)), std::to_string(static_cast<int>(w.to)) }).c_str());
					}
					AddAction(items, a, "life_job", r.keepsJob ? "Stay home with me" : "Keep your work by day", r.keepsJob ? "No more work - {he} stays home." : "8 to 16 {his} old work, then home.");
					if (pc && pc->IsInteriorCell() && pc->GetFormID() != r.homeCell && a->GetParentCell() == pc && r.outWithYou)
						AddAction(items, a, "life_relocate", "Let's live here instead", "Move house: this house becomes your home together. {He} asks again where you sleep and where the kitchen is.");
					AddAction(items, a, "life_moveout", "Move out", "{He} goes back to {his} old place.", true);
				}
			} else {
				items.push_back({ "info", "", Fill("{n} isn't near you. Gestures, conversation and affection only work face to face.", a) });
			}
			if (const auto op = StyleOpinion(a); !op.empty()) items.push_back({ "info", "", op });
			items.push_back({ "header", "", "What {n} may do" });
			items.back().label = Fill("What {n} may do", a);
			Item t1{ "toggle", "tog:init", Fill("{He} may show affection on {his} own", a), "Hugs, kisses, gifts, dates." };
			t1.value = r.initAllowed ? 1 : 0;
			items.push_back(t1);
			Item t2{ "toggle", "tog:initsex", Fill("{He} may try to seduce you", a), "Asks for intimacy when desire runs high." };
			t2.value = r.initSexAllowed ? 1 : 0;
			items.push_back(t2);
			{   // (1.1) who takes the lead - by nature, {him}, or you
				const bool natural = TakesLead(a) && r.leadOverride < 0;
				const std::string cur = r.leadOverride == 1 ? Fill("{He} leads", a) : r.leadOverride == 0 ? Tr("You lead") :
					(natural ? Fill("By nature ({he} leads)", a) : Tr("By nature"));
				items.push_back({ "action", "tog:lead", Tf("Who takes the lead: {0}", { cur }), Fill("A changes it. Leading means {he} makes the first move, asks you out, proposes - and leads in intimate scenes.", a) });
			}
			{   // (1.3) Heartbound's voice for {him}: automatic by {his} voice type, or one you pick (you hear a sample at once)
				const auto npc = a->GetActorBase();
				const auto list = VoiceChoices(npc && npc->GetSex() == RE::SEX::kFemale);
				if (!list.empty()) {
					auto nameOf = [&](const char* f) -> std::string {
						for (auto& c : list) if (f && std::strcmp(c.folder, f) == 0) return c.name;
						return f ? std::string(f) : Tr("silent");
					};
					const std::string cur = r.voicePick ? nameOf(VoiceFolderOf(a)) : Tf("Automatic ({0})", { nameOf(AutoVoiceFolder(a)) });
					items.push_back({ "action", "tog:voice", Tf("Voice: {0}", { cur }), Fill("A changes it - you hear {him} at once. Automatic picks a voice by {his} voice in Skyrim. More voices come with the Heartbound Voices packs.", a) });
				}
			}
			items.push_back({ "danger", "confirm:reset", "Forget everything with this person", "Resets all values." });
			return card.str();
		}

		std::string PageGestures(std::vector<Item>& items)
		{
			items.push_back({ "header", "", "Catch their eye" });
			items.push_back({ "action", "act:gesture_wink", "Wink", "Small and cheeky – works on the playful and the passionate." });
			items.push_back({ "action", "act:gesture_kisshand", "Blow a kiss", "Romantic – anyone who finds you attractive will blush." });
			items.push_back({ "action", "act:gesture_dance", "Dance", "The playful love it, the proud find it embarrassing." });
			items.push_back({ "action", "act:gesture_bow", "Gallant bow", "The proud and the romantic appreciate good manners." });
			items.push_back({ "action", "act:gesture_laugh", "Laugh heartily", "Laughter is contagious." });
			items.push_back({ "action", "act:gesture_salute", "Salute", "For the proud and the devoted." });
			items.push_back({ "info", "", "Everyone who can see you reacts – depending on their personality and how attractive they find you. The same audience grows bored over time." });
			return "{\"type\":\"title\",\"title\":\"Gestures\",\"subtitle\":\"Like in Fable: show yourself off!\"}";
		}

		std::string PageSettings(std::vector<Item>& items)
		{
			items.push_back({ "header", "", "Settings" });
			std::vector<std::string> cats;
			for (auto& d : SettingDefs())
				if (std::string_view(d.cat) != "MCM" && std::ranges::find(cats, d.cat) == cats.end()) cats.push_back(d.cat);
			for (auto& c : cats) items.push_back({ "nav", "nav:cat:" + c, c });
			items.push_back({ "header", "", "Animations" });
			items.push_back({ "nav", "nav:scenes", "Choose scenes", "Pick which OStim scenes play for a kiss, a hug, a dance, cuddling …" });
			items.push_back({ "header", "", "ORomance" });
			items.push_back({ "action", "act:import", "Import values from ORomance", "Takes over affection and partners from ORomance (Plus)." });
			items.push_back({ "header", "", "Remove Heartbound" });
			items.push_back({ "danger", "confirm:uninstall", "Prepare to uninstall", "Releases everyone who lives with you or follows you, cancels dates and switches Heartbound off in this save. Then save, quit and remove the mod." });
			return "{\"type\":\"title\",\"title\":\"Settings\",\"subtitle\":\"Apply to all saves\"}";
		}

		std::string PageOutfit(std::vector<Item>& items)
		{
			const auto pieces = WornPieces();
			if (pieces.empty()) items.push_back({ "info", "", "You aren't wearing anything." });
			for (auto o : pieces) {
				bool own = false;
				const auto l = Look(o, &own);
				const auto autoL = AutoLook(o);
				const std::string id = std::to_string(o->GetFormID());
				items.push_back({ "header", "", o->GetName() });
				const std::string why = own ? autoL.why : l.why;   // (1.2.5) the value from an Outfits file has its own reason
				const std::string how = own ? Tr("Your own value.") : (why.empty() ? Tr("Automatic.") : Tf("Automatic ({0}).", { Tr(why) }));
				Item a;
				a.kind = "number"; a.id = "fit:" + id + ":a"; a.label = "Attraction"; a.hint = how + " " + Tr("Fine and elegant clothes attract, rags put people off.");
				a.value = l.attr; a.min = -10; a.max = 10; a.step = 1;
				items.push_back(a);
				Item f;
				f.kind = "number"; f.id = "fit:" + id + ":f"; f.label = "Fear"; f.hint = how + " " + Tr("The bold like it, the shy shrink back.");
				f.value = l.fear; f.min = 0; f.max = 30; f.step = 1;
				items.push_back(f);
				if (l.reveal > 0) items.push_back({ "info", "", Tf("Revealing: {0} of 10. Desire draws some people in - the shy and the proper are put off, above all in a temple or a castle.", { std::to_string(l.reveal) }) });   // (1.2.5)
				if (own) items.push_back({ "action", "fitreset:" + id, "Back to automatic", "Use Heartbound's own estimate for this piece." });
			}
			if (!pieces.empty() && Revealing() >= 10) items.push_back({ "info", "", "Nothing on your body: some like what they see, others look away." });   // (1.2.5)
			items.push_back({ "info", "", "Like in Fable, what you wear makes you attractive or fearsome. Fine clothes attract more than armor. Heartbound guesses from the material, the name and the Outfit Recognition Framework; for pieces from other mods you can set your own values – they are kept for that piece." });
			return "{\"type\":\"title\",\"title\":\"Your outfit\",\"subtitle\":\"Left/Right changes a value\"}";
		}

		std::string PageScenes(std::vector<Item>& items)
		{
			items.push_back({ "header", "", "Categories" });
			for (auto& [key, label] : SceneCategories()) {
				const int n = ChosenCount(key);
				items.push_back({ "nav", "nav:scn:" + key, label,
					n ? Tf("{0} chosen - only these play.", { std::to_string(n) }) : "Automatic - Heartbound picks fitting scenes.",
					n ? std::to_string(n) + " / " + std::to_string(CandidateCount(key)) : "Auto" });
			}
			items.push_back({ "info", "", "Tick the scenes you like in a category. Only ticked scenes play there; with none ticked, Heartbound chooses by itself. Sex scenes are left to OStim and the place." });
			return "{\"type\":\"title\",\"title\":\"Choose scenes\",\"subtitle\":\"Your own animations per moment\"}";
		}

		std::string PageSceneCat(std::vector<Item>& items, const std::string& cat)
		{
			std::string label = cat;
			for (auto& [k, l] : SceneCategories()) if (k == cat) label = l;
			items.push_back({ "header", "", label });
			if (ChosenCount(cat)) items.push_back({ "action", "scnclear:" + cat, "Back to automatic", "Untick everything in this category." });
			const auto list = SceneList(cat);
			if (list.empty()) items.push_back({ "info", "", "No fitting scenes installed for this." });
			for (auto& [id, name, hint, on] : list) {
				Item it;
				it.kind = "toggle";
				it.id = "scn:" + cat + ":" + id;
				it.label = name;
				it.hint = hint;
				it.value = on ? 1 : 0;
				items.push_back(it);
			}
			return "{\"type\":\"title\",\"title\":" + Q(label) + ",\"subtitle\":" + Q(Tf("{0} scenes - A ticks / unticks", { std::to_string(list.size()) })) + "}";
		}

		std::string PageCategory(std::vector<Item>& items, const std::string& cat)
		{
			items.push_back({ "header", "", cat });
			for (auto& d : SettingDefs()) {
				if (cat != d.cat) continue;
				Item it;
				it.key = d.key;
				it.id = std::string("set:") + d.key;
				it.label = d.label;
				it.hint = d.help;
				it.value = Cfg(d.key);
				it.min = d.min;
				it.max = d.max;
				it.step = d.step;
				if (!d.options.empty()) {
					it.kind = "choice";
					for (auto o : d.options) it.options.push_back(o);
				} else if (d.min == 0 && d.max == 1) {
					it.kind = "toggle";
				} else {
					it.kind = "number";
					it.unit = d.unit ? d.unit : "";
				}
				items.push_back(it);
			}
			return "{\"type\":\"title\",\"title\":" + Q(cat) + ",\"subtitle\":\"Left/Right changes the value\"}";
		}

		// the quick dialogue (hold Activate on someone): like Skyrim's own dialogue - the usual things on top,
		// the rest in small sub-menus so the list stays short. group: "" top, "aff", "out", "future"
		std::string PageTalk(std::vector<Item>& items, RE::Actor* a, const std::string& group = "")
		{
			std::vector<Item> all;
			PagePerson(all, a);
			bool night = false;
			for (auto& it : all) if (it.kind == "header" && it.label == "In the night") night = true;
			std::vector<std::string> done;
			auto take = [&](std::initializer_list<const char*> ids) {
				for (const char* id : ids)
					for (auto& it : all)
						if (it.kind == "action" && it.id == std::string("act:") + id && std::ranges::find(done, it.id) == done.end()) { items.push_back(it); done.push_back(it.id); break; }
			};
			auto has = [&](std::initializer_list<const char*> ids) {
				for (const char* id : ids) for (auto& it : all) if (it.kind == "action" && it.id == std::string("act:") + id) return true;
				return false;
			};
			const std::string me = std::to_string(a->GetFormID());
			if (group == "aff") take({ "hug", "kiss", "hands", "embrace", "carry", "bed", "intimate" });
			else if (group == "out") take({ "dance", "dinner", "date", "whisper" });
			else if (group == "future") {
				take({ "relationship", "propose", "marry_private", "marry_temple", "fr_offer", "fr_best", "fr_plus", "fr_plus_end", "fr_more", "life_movein", "life_relocate", "life_job", "apologize", "poly_talk", "fr_end" });
				for (auto& it : all)   // workplaces
					if (it.kind == "action" && (it.id.starts_with("act:life_work:") || it.id == "act:life_quitwork") && std::ranges::find(done, it.id) == done.end()) { items.push_back(it); done.push_back(it.id); }
			} else {
				if (night) take({ "bed", "intimate" });
				take({ "life_home_bed", "life_home_kitchen", "life_home_done", "life_home_here", "talk", "compliment", "flirt", "gift", "life_follow", "life_unfollow" });
				if (has({ "hug", "kiss", "hands", "embrace", "carry", "bed", "intimate" })) items.push_back({ "nav", "nav:talk:aff:" + me, "Affection…", "Hug, kiss, hold hands, cuddle…" });
				if (has({ "dance", "dinner", "date", "whisper" })) items.push_back({ "nav", "nav:talk:out:" + me, "Go out together…", "Dance, dine, a date…" });
				if (has({ "relationship", "propose", "marry_private", "marry_temple", "fr_offer", "fr_best", "fr_plus", "fr_more", "life_movein", "life_relocate", "life_job", "apologize", "poly_talk" }))
					items.push_back({ "nav", "nav:talk:future:" + me, GetRel(a).friendMode ? "Our friendship…" : "Our future…", "Where the two of you are heading." });
				if (items.empty())
					for (auto& it : all) if (it.kind == "info") { items.push_back(it); break; }
				items.push_back({ "nav", "nav:person:" + me, "More…", Fill("Everything about you and {n}.", a) });
			}
			const auto& r = GetRel(a);
			std::string mood = Tr(MoodText(a, r));
			if (const int dl = DrunkLevel(a); dl > 0) {   // you can see it on her
				static const char* lv[] = { "", "{He}'s a little tipsy.", "{He}'s had a few too many.", "{He} can barely stand." };
				mood += " " + Fill(lv[dl], a);
			}
			return "{\"type\":\"talk\",\"name\":" + Q(Name(a)) + ",\"stage\":" + Q(r.friendMode ? FriendLevelName(r.fLevel) : StageName(ShownStage(r), IsFemale(a))) +
				(r.friendMode ? ",\"friend\":true" : "") + ",\"mood\":" + Q(mood) + "}";
		}

		std::string PageHelp(std::vector<Item>& items)
		{
			struct Section { const char* title; std::vector<const char*> lines; };
			const Section sections[] = {
				{ "Opening Heartbound", {
					"Quick dialogue: look at someone and HOLD Activate (E / A) for about half a second. A short press is Skyrim's normal talk.",
					"Main menu: press H (configurable in the MCM) or hold D-pad down. Looking at someone opens their page.",
					"In Skyrim's own dialogue, “About us...” opens Heartbound for that person too.",
					"In the menu: D-pad or left stick selects, A confirms, B goes back. Left/right changes values.",
					"Requests from people: A accepts, X picks the second choice (“Not now” or “More...”), B declines." } },
				{ "Getting closer", {
					"Affection grows through conversation, compliments, gifts, gestures and time together. Desire grows through flirting and kisses.",
					"Stages: Stranger → Acquaintance → Friend → Smitten. Then make it official: Partner → Engaged → Married.",
					"A greyed-out choice tells you why it is not possible yet. Hugs, dancing and dinner open at Friend; kisses, holding hands and dates at Smitten; carrying and sharing a bed at Partner.",
					"Admirers: anyone who finds you attractive will seek you out. Charm grows with Speech, fame, fine clothes, jewelry and cleanliness." } },
				{ "Friendship", {
					"“Offer your friendship” on someone's page: if they agree too, you are friends - with no romance between you. Their romantic feelings are frozen, not lost.",
					"Friendship grows with everyone - even before you are friends. Someone who isn't drawn to you romantically can still like you: a pastel-blue heart when you pass by or make a gesture. Once they like you enough, they may ask you themselves.",
					"Friend → Good friend → Close friend → Best friend. Talking, hugs, gifts, dinner, dancing and a drink together let it grow; a friendship forgives more than love and only fades after a week apart.",
					"Best friends need a close friendship and both of you agreeing. How many you may have is set in Settings → Friends (normally 1, 0 = unlimited). Best friends can agree on “friends with benefits”.",
					"Friends hug you, buy you a drink, and tell you honestly how things stand with your partners - or who secretly has an eye on you. Skyrim's own rank follows: close friends become confidants, best friends allies who fight at your side.",
					"Close friends can move in with you (“Move in with me (as friends)”). Show them a bed of their own - not the one you share with a partner.",
					"From close friend on: “Maybe you're more to me than a friend”. They may say yes, need a few days to think (then they bring it up themselves) - or say no, which strains the friendship for a while." } },
				{ "Dates and marriage", {
					"Dates: the other person picks the place and a time between 21:00 and 23:00. A quest marker shows the way. Stand someone up and they will be hurt.",
					"Cancel a date in the main menu. Dinner works in an inn; dancing needs a tavern or open sky and room.",
					"Proposal: as Partner with high affection and trust. Marry in a private ceremony or at the Temple of Mara (Amulet of Mara)." } },
				{ "Follow me and living together", {
					"“Follow me”: anyone can come along, but they decide. They are not a follower; “You can go now” or “Go home now” sends them back.",
					"Living together (from Smitten): “Live with me”, then in your home “This is your home now”, “Here is our bed”, “Here is the kitchen” and “That's everything”.",
					"Up to 8 people can live with you. Someone with a real job keeps working from 8 to 16 unless you ask them to stay home.",
					"“Let's live here instead” moves you all to another home; “Move out” ends it." } },
				{ "Closeness and scenes", {
					"Lie down in bed (Go To Bed) and a partner may join you. After a bed scene you can fall asleep together.",
					"Some people take the lead (\"Commanding\"): they make the first move, ask you out, ask you to be theirs, propose - and lead in scenes. On each person's page you can choose who leads.",
					"\"Domineering\" people (Uthgerd, for one) go further: they don't court you, they expect to be courted. Praise and fine gifts win them, cheap ones insult them; they make demands, summon you, are quick to jealousy and slow to forgive.",
					"\"Clingy\" people need to hear it: they come to you often - do you still love them, may they hold your hand - and now and then ask if they're getting on your nerves. Say \"a little\" and they try to give you space for a few days. Quick to jealousy, quick to forgive.",
					"\"Fickle\" people fall for you fast - and lose interest just as fast when nothing new happens. Dates, dances, surprises keep them.",
					"\"Aloof\" people are cool and distant: slow to thaw, they rarely come to you or say it. But when they do, it counts double - and they are loyal like no one else.",
					"\"Guilt-tripping\" people make you feel guilty when you say no, miss a wish or leave them alone: \"No, it's fine... I'm not important anyway.\" Comfort them and they'll try it again.",
					"Partners sometimes come by just to say \"I love you\" - one button, nothing to decide.",
					"During an OStim scene, the menu key toggles between free camera and first person (POV).",
					"The full guide is on the Nexus page of Heartbound." } },
				{ "Removing Heartbound", {
					"Settings → “Prepare to uninstall”: everyone who lives with you or follows you goes back to their own life, dates are cancelled and Heartbound switches off in this save.",
					"Then save to a new save, quit, remove the mod and load that save. Changed your mind? Open Heartbound and switch it back on." } },
			};
			for (const auto& sec : sections) {
				items.push_back({ "header", "", sec.title });
				for (auto l : sec.lines) items.push_back({ "info", "", l });
			}
			return "{\"type\":\"title\",\"title\":\"Help & controls\",\"subtitle\":\"Heartbound 1.1\"}";
		}

		std::string Build()
		{
			std::vector<Item> items;
			std::string card;
			RE::Actor* a = person ? RE::TESForm::LookupByID<RE::Actor>(person) : nullptr;
			if (HBOff()) {   // (1.1) prepared for removal: only the way back
				page = "main";
				card = "{\"type\":\"title\",\"title\":\"Heartbound is switched off\",\"subtitle\":\"Prepared for removal in this save\"}";
				items.push_back({ "info", "", "Save to a new save, quit the game, remove Heartbound and load that save. Changed your mind? Switch it back on." });
				items.push_back({ "action", "do:reenable", "Switch Heartbound back on" });
			}
			else if (page == "main") card = PageMain(items);
			else if (page == "people") card = PagePeople(items);
			else if (page == "gestures") card = PageGestures(items);
			else if (page == "settings") card = PageSettings(items);
			else if (page == "help") card = PageHelp(items);
			else if (page.starts_with("cat:")) card = PageCategory(items, page.substr(4));
			else if (page == "scenes") card = PageScenes(items);
			else if (page == "outfit") card = PageOutfit(items);
			else if (page.starts_with("scn:")) card = PageSceneCat(items, page.substr(4));
			else if (page == "person" && a) card = PagePerson(items, a);
			else if (page == "talk" && a) card = PageTalk(items, a);
			else if (page.starts_with("talk:") && a) card = PageTalk(items, a, page.substr(5));
			else if (page == "confirm_uninstall") {
				card = "{\"type\":\"title\",\"title\":\"Prepare to uninstall?\",\"subtitle\":\"Heartbound stops in this save. Your relationships stay stored - if you switch it back on, they are still there.\"}";
				items.push_back({ "danger", "do:uninstall", "Yes, switch Heartbound off" });
				items.push_back({ "nav", "back", "No, go back" });
			}
			else if (page == "confirm") {
				card = "{\"type\":\"title\",\"title\":\"Are you sure?\",\"subtitle\":" + Q(a ? Fill("{n} will lose every memory of you.", a) : "") + "}";
				items.push_back({ "danger", "do:reset", "Yes, forget" });
				items.push_back({ "nav", "back", "No, go back" });
			} else {
				page = "main";
				card = PageMain(items);
			}
			std::ostringstream o;
			o << "{\"page\":" << Q(page) << ",\"card\":" << card << ",\"items\":[";
			for (size_t k = 0; k < items.size(); ++k) o << (k ? "," : "") << ItemJson(items[k]);
			o << "],\"canBack\":" << (history.empty() ? "false" : "true") << "}";
			return TrJson(o.str());   // (1.2) every text on the page in the player's language
		}

		void Render()
		{
			const std::string js = ("setLang(" + (LangActive() ? LangPageWords() : std::string("{}")) + ");") + "render(" + Build() + ");";
			SKSE::GetTaskInterface()->AddUITask([js] {
				if (!prisma || !prisma->IsValid(menuView)) return;
				prisma->Invoke(menuView, js.c_str());
			});
		}

		void Go(const std::string& p)
		{
			history.push_back(page);
			page = p;
			Render();
		}

		RE::FormID talkHeld = 0;   // the quick dialogue: she stands still and looks at you while you choose
		bool talkSession = false;
		bool talkActed = false;
		bool activateHoldFired = false;   // the long press opened our dialogue
		std::chrono::steady_clock::time_point talkOpenedAt{};   // (1.1) when the quick dialogue opened
		RE::FormID talkReopen = 0;
		std::chrono::steady_clock::time_point menuClosedAt{};   // (1.4) when our menu last closed (a pick, B)
		RE::FormID menuClosedWith = 0;                          // and with whom                               // (1.1) Skyrim's dialogue slipped in: open ours again once it is gone
		bool activateNeedsPress = false;  // after our menu closed: only a fresh press of Activate counts again
		std::chrono::steady_clock::time_point activateDownAt{};   // (1.2.6) our own clock for the press: Skyrim's HeldDuration can run on from the press before

		// ---- dialogue camera: like Skyrim's own conversation view - you turn to her, the camera moves in close
		struct DialogCam
		{
			bool active = false;
			bool third = false;
			float zoom = 0.0f;
			RE::NiPoint3 offset{};
			float fov = 0.0f;
			bool hudWasShown = true;
			bool pending = false;   // (1.2.6) the restore waits for a game menu (inventory, map ...) to close
		} dcam;
		bool g_camLegacy = false;   // self-test only: the old one-time zoom restore, to compare

		// (1.2.6) a game menu is open (inventory, map, magic, journal ...): no camera changes, no questions in it
		bool GameMenuOpen()
		{
			auto ui = RE::UI::GetSingleton();
			if (!ui) return false;
			if (ui->GameIsPaused()) return true;
			for (auto m : { RE::InventoryMenu::MENU_NAME, RE::MagicMenu::MENU_NAME, RE::MapMenu::MENU_NAME, RE::JournalMenu::MENU_NAME,
					 RE::TweenMenu::MENU_NAME, RE::StatsMenu::MENU_NAME, RE::ContainerMenu::MENU_NAME, RE::BarterMenu::MENU_NAME,
					 RE::FavoritesMenu::MENU_NAME, RE::LockpickingMenu::MENU_NAME, RE::BookMenu::MENU_NAME, RE::SleepWaitMenu::MENU_NAME,
					 RE::GiftMenu::MENU_NAME, RE::CraftingMenu::MENU_NAME, RE::TrainingMenu::MENU_NAME })
				if (ui->IsMenuOpen(m)) return true;
			return false;
		}

		RE::ThirdPersonState* ThirdState(RE::PlayerCamera* cam)
		{
			if (!cam || !cam->IsInThirdPerson()) return nullptr;
			return static_cast<RE::ThirdPersonState*>(cam->currentState.get());
		}

		void DialogCamStart(RE::Actor* a)
		{
			auto p = RE::PlayerCharacter::GetSingleton();
			auto cam = RE::PlayerCamera::GetSingleton();
			if (!p || !cam || !a || dcam.active || dcam.pending || !Cfg("dialogueCam")) return;
			if (GameMenuOpen()) { spdlog::info("dialogue camera skipped: a game menu is open"); return; }
			if (!cam->IsInThirdPerson() && !cam->IsInFirstPerson()) return;   // free camera, scene camera: leave it alone
			// like Skyrim's own conversation: through your eyes, her face and shoulders filling the view, you out of the picture
			dcam.third = cam->IsInThirdPerson();
			if (auto t = ThirdState(cam)) {
				dcam.zoom = t->targetZoomOffset;
				if (!g_camLegacy) t->savedZoomOffset = t->targetZoomOffset;   // (1.4) what Skyrim itself goes back to
			}
			if (dcam.third) cam->ForceFirstPerson();
			dcam.fov = cam->GetRuntimeData2().worldFOV;
			cam->GetRuntimeData2().worldFOV = std::max(42.0f, dcam.fov - 20.0f);
			dcam.active = true;
			// Skyrim's HUD (crosshair, "A Talk") goes away, as in a real conversation; our own view is not part of it
			if (auto q = RE::UIMessageQueue::GetSingleton()) q->AddMessage(RE::HUDMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide, nullptr);
			// turn to her and look at her face
			auto aim = [](RE::PlayerCharacter* pl, RE::Actor* her) {
				RE::NiPoint3 face = her->GetPosition() + RE::NiPoint3(0, 0, 115);
				if (auto root = her->Get3D())
					if (auto head = root->GetObjectByName("NPC Head [Head]")) face = head->world.translate;
				RE::NiPoint3 eye = pl->GetPosition() + RE::NiPoint3(0, 0, 118);
				if (auto root = pl->Get3D(true))
					if (auto head = root->GetObjectByName("NPC Head [Head]")) eye = head->world.translate;
				const auto d = face - eye;
				const float flat = std::max(30.0f, std::sqrt(d.x * d.x + d.y * d.y));
				pl->SetHeading(std::atan2(d.x, d.y));
				pl->SetLooking(-std::atan2(d.z - 4.0f, flat));
			};
			aim(p, a);
			spdlog::info("dialogue camera on (was {}), fov {:.0f} -> {:.0f}", dcam.third ? "third person" : "first person", dcam.fov, cam->GetRuntimeData2().worldFOV);
		}

		void DialogCamEnd()
		{
			if (!dcam.active && !dcam.pending) return;
			dcam.active = false;
			// (1.2.6) Nexus freeze: our camera went back to third person while the inventory had just opened. Inside a game
			// menu the camera stays as it is; it goes back the moment the menu closes (GameMenuClosed)
			if (GameMenuOpen()) {
				if (!dcam.pending) {
					spdlog::info("dialogue camera: a game menu is open - back when it closes");
					// (1.4) not only on Skyrim's "menu closed": a pause that came from a web menu (ours, another mod's) ends without
					// one, and the camera stayed in first person, narrow, "zoomed in". It looks for itself as well.
					static std::atomic<int> watch{ 0 };
					const int my = ++watch;
					std::thread([my] {
						for (int i = 0; i < 2000 && watch == my; ++i) {
							std::this_thread::sleep_for(std::chrono::milliseconds(300));
							SKSE::GetTaskInterface()->AddUITask([my] {
								if (watch != my || !dcam.pending) { if (watch == my) ++watch; return; }
								if (!GameMenuOpen()) { spdlog::info("dialogue camera back - the pause is over"); DialogCamEnd(); }
							});
						}
					}).detach();
				}
				dcam.pending = true;
				return;
			}
			dcam.pending = false;
			auto cam = RE::PlayerCamera::GetSingleton();
			if (!cam) return;
			cam->GetRuntimeData2().worldFOV = dcam.fov;
			if (auto q = RE::UIMessageQueue::GetSingleton()) q->AddMessage(RE::HUDMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kShow, nullptr);
			if (dcam.third) {
				cam->ForceThirdPerson();
				const float z = dcam.zoom;
				if (g_camLegacy) {
					SKSE::GetTaskInterface()->AddTask([z] {
						if (auto t = ThirdState(RE::PlayerCamera::GetSingleton())) { t->targetZoomOffset = z; t->currentZoomOffset = z; }
					});
				} else {
					// back over your shoulder, at your own zoom. (1.4) Nexus: "hold E for the menu, leave it - the camera is zoomed
					// in". Skyrim's own way back from first person sets the zoom a moment later from its saved value, over the one
					// write that was here. Now the saved value is yours as well, and the zoom is set again for a moment.
					auto put = [z] {
						if (dcam.active) return;   // the menu opened again in the meantime
						if (auto t = ThirdState(RE::PlayerCamera::GetSingleton())) { t->targetZoomOffset = z; t->currentZoomOffset = z; t->savedZoomOffset = z; }
					};
					SKSE::GetTaskInterface()->AddTask(put);
					std::thread([put] {
						for (int i = 0; i < 12; ++i) {
							std::this_thread::sleep_for(std::chrono::milliseconds(60));
							SKSE::GetTaskInterface()->AddTask(put);
						}
					}).detach();
				}
			}
			spdlog::info("dialogue camera off");
		}

		void DoClose()
		{
			menuOpen = false;
			menuClosedAt = std::chrono::steady_clock::now();
			menuClosedWith = talkHeld ? talkHeld : person;
			BlockActivate(false);   // back after 0.6 s - the A that closed the menu is long released by then
			activateHoldFired = false;
			activateNeedsPress = true;
			DialogCamEnd();
			if (talkHeld && !talkActed) {
				if (auto a = RE::TESForm::LookupByID<RE::Actor>(talkHeld)) SendEvent("HB_Initiative", "talk_release", 0.0f, a);
			}
			talkHeld = 0;
			talkActed = false;
			talkSession = false;
			if (!prisma || !prisma->IsValid(menuView)) return;
			prisma->Unfocus(menuView);
			prisma->Hide(menuView);
		}

		// ---------------------------------------------------------- commands from the page
		void OnCommand(const char* arg)
		{
			std::string c = arg ? arg : "";
			SKSE::GetTaskInterface()->AddTask([c] {
				std::scoped_lock l(Lock());
				spdlog::info("menu: {}", c);
				RE::Actor* a = person ? RE::TESForm::LookupByID<RE::Actor>(person) : nullptr;
				if (c == "close") { SKSE::GetTaskInterface()->AddUITask([] { DoClose(); }); return; }
				if (c == "back") {
					if (history.empty()) { SKSE::GetTaskInterface()->AddUITask([] { DoClose(); }); return; }
					page = history.back();
					history.pop_back();
					Render();
					return;
				}
				if (c.starts_with("nav:talk:")) {   // nav:talk:<group>:<formid>
					const auto rest = c.substr(9);
					const auto p = rest.find(':');
					if (p != std::string::npos) { person = static_cast<RE::FormID>(std::stoul(rest.substr(p + 1))); Go("talk:" + rest.substr(0, p)); }
					return;
				}
				if (c.starts_with("nav:person:")) {
					person = static_cast<RE::FormID>(std::stoul(c.substr(11)));
					Go("person");
					return;
				}
				if (c.starts_with("nav:")) { Go(c.substr(4)); return; }
				if (c.starts_with("set:")) {
					const auto rest = c.substr(4);
					const auto p = rest.find(':');
					if (p != std::string::npos) {
						try { SetCfg(rest.substr(0, p), std::stoi(rest.substr(p + 1))); } catch (...) {}
					}
					Render();
					return;
				}
				if (c.starts_with("scn:")) {
					const auto rest = c.substr(4);
					const auto p = rest.find(':');
					if (p != std::string::npos) ToggleUserScene(rest.substr(0, p), rest.substr(p + 1));
					Render();
					return;
				}
				if (c.starts_with("fit:")) {   // fit:<formid>:a|f:<value>
					std::stringstream ss(c.substr(4));
					std::string id, which, val;
					std::getline(ss, id, ':'); std::getline(ss, which, ':'); std::getline(ss, val, ':');
					try {
						if (auto o = RE::TESForm::LookupByID<RE::TESObjectARMO>(static_cast<RE::FormID>(std::stoul(id)))) {
							auto l = Look(o);
							(which == "a" ? l.attr : l.fear) = std::stoi(val);
							SetLook(o, l.attr, l.fear);
							spdlog::info("outfit: {} set to attraction {} fear {}", o->GetName(), l.attr, l.fear);
						}
					} catch (...) {}
					Render();
					return;
				}
				if (c.starts_with("fitreset:")) {
					try { if (auto o = RE::TESForm::LookupByID<RE::TESObjectARMO>(static_cast<RE::FormID>(std::stoul(c.substr(9))))) ResetLook(o); } catch (...) {}
					Render();
					return;
				}
				if (c.starts_with("scnclear:")) { ClearUserScenes(c.substr(9)); Render(); return; }
				if (c.starts_with("tog:") && a) {
					Rel& r = GetRel(a);
					if (c == "tog:init") r.initAllowed = !r.initAllowed;
					if (c == "tog:initsex") r.initSexAllowed = !r.initSexAllowed;
					if (c == "tog:lead") r.leadOverride = r.leadOverride == -1 ? 1 : r.leadOverride == 1 ? 0 : -1;
					if (c == "tog:voice") {   // automatic -> each voice in turn -> automatic
						const auto npc = a->GetActorBase();
						const auto list = VoiceChoices(npc && npc->GetSex() == RE::SEX::kFemale);
						size_t i = 0;
						if (r.voicePick) { while (i < list.size() && VoiceHash(list[i].folder) != static_cast<std::uint32_t>(r.voicePick)) ++i; ++i; }
						r.voicePick = i < list.size() ? VoiceHash(list[i].folder) : 0;
						spdlog::info("voice: {} now {}", Name(a), r.voicePick ? list[i].folder : "automatic");
						Speak(a, "How thoughtful of you.");   // a sample, recorded in every voice
					}
					Render();
					return;
				}
				if (c == "confirm:reset") { Go("confirm"); return; }
				if (c == "confirm:uninstall") { Go("confirm_uninstall"); return; }
				if (c == "do:uninstall" || c == "do:reenable") {
					SKSE::GetTaskInterface()->AddUITask([] { DoClose(); });
					SendEvent("HB_Action", c == "do:uninstall" ? "uninstall" : "reenable", 0, nullptr);
					return;
				}
				if (c == "do:reset" && a) {
					ForgetEverything(a);   // (1.3.1) one place for the whole reset (the self-test uses it too)
					Toast(Fill("You and {n} – back to the very beginning.", a), 0);
					page = "person";
					history.clear();
					Render();
					return;
				}
				if (c.starts_with("act:")) {
					const auto act = c.substr(4);
					if (talkHeld) talkActed = true;   // she stays held until this is over
					// actions that need the game's script side: close the page and hand over to Papyrus
					SKSE::GetTaskInterface()->AddUITask([] { DoClose(); });
					if (act == "cancel_date") {
						if (auto ra = RE::TESForm::LookupByID<RE::Actor>(g_rdv.actor)) {
							Rel& r = GetRel(ra);
							r.aff = std::max(0.0f, r.aff - 3.0f);
							Toast(Fill("You cancelled your date with {n}.", ra), 0);
							SendEvent("HB_Initiative", "meet_release", 0, ra);
						}
						g_rdv = {};
						return;
					}
					SendEvent("HB_Action", act, 0, (act.starts_with("gesture_") || act == "import") ? nullptr : a);
					return;
				}
			});
		}

		// ---------------------------------------------------------- prompt
		struct PromptText
		{
			std::string title, quote, a, x, b;
		};

		PromptText PromptFor(RE::Actor* a, const std::string& act)
		{
			auto pick = [](std::initializer_list<const char*> l) { return Pick(std::vector<const char*>(l)); };
			Rel* r = FindRel(a->GetFormID());
			if (auto sp = FindSpecial(a)) {   // famous women speak with their own words
				if (act == "reunion" && sp->reunion) return { "{n} missed you!", sp->reunion, "Take {him} in your arms", "A quick hello", "Turn away" };
				if (act == "confess" && sp->confess) return { "{n} has something to tell you", sp->confess, "I feel the same", "I need time", "I don't feel that way" };
			}
			// (1.1) the best friend asks - rarely - whether you'd like to; two honest answers, neither hurts the friendship
			if (act == "love_say") {   // (1.1) just to say it - one button
				const int pp = GetTraits(a).pers;
				if (pp == kAloof) return { "{n} stops you", pick({ "I'm not good at saying this. …I love you. There. I said it.", "Don't make a thing of it. …I love you." }), "I love you too", "", "" };
				if (pp == kDomineering) return { "{n} looks at you", pick({ "Don't let it go to your head. …I love you." }), "I love you too", "", "" };
				return { "{n} smiles at you", pick({ "I just wanted to say… I love you.", "Nothing. I just love you, that's all.", "Hey. I love you. That's it. Go on.",
					"I was just thinking about you. …I love you." }), "I love you too", "", "" };
			}
			if (act == "guilt_trip") return { "{n} sighs", pick({ "No, it's fine. Really. I'm used to not being important.", "Don't worry about me. Nobody ever does.",
				"I waited, you know. …But it's fine. You had better things to do.", "You go on. I'll be here. Alone. As always." }), "You are important to me", "", "Stop guilt-tripping me" };
			if (act == "cling_ask") {   // (1.1) Clingy
				if (r && r->friendMode) return { "{n} needs to hear it", pick({ "We're still friends, right? You'd tell me if I did something wrong?", "You're not angry with me, are you? We're still friends?" }), "Of course we are", "", "Not now" };
				if (r && r->stage >= kPartner) return { "{n} needs to hear it", pick({ "Do you still love me?", "You'd tell me if something was wrong, right? …Do you still love me?",
					"Can I ask you something? …You still love me, don't you?", "Tell me you love me. Just once more." }), "Of course I do", "", "Not now" };
				return { "{n} needs to hear it", pick({ "You do like me, don't you? Even a little?", "Am I… am I special to you? Just a little?" }), "Of course you are", "", "Not now" };
			}
			if (act == "cling_nerve") return { "{n} looks unsure", pick({ "I'm not getting on your nerves, am I? You can tell me.", "I ask you that a lot, don't I? …Am I too much?" }),
				"Never - ask me anything", "", "A little, honestly" };
			if (act == "fr_npc_offer") return { "{n} wants to ask you something", pick({ "Can I say something? I like having you around. Friends?",
				"You know, I don't have many people I'd call a friend. I'd like you to be one.", "Hey. I think we get along. How about it - friends?" }),
				"Gladly - friends", "", "I'd rather not" };
			if (act == "fr_plus_ask") return { "{n} has a question - between friends", pick({ "So… it's just us. Would you want to? No strings - we stay friends either way.",
				"Can I ask you something odd? Would you… with me? Just as friends. Say no and nothing changes.", "Hey. How about it - you and me, tonight? Still friends after, I promise." }),
				"Why not - but we stay friends", "", "I'd rather we just stay friends" };
			if (GetTraits(a).pers == kDomineering) {   // (1.1) Domineering: she expects, she does not ask
				if (act == "summon") return { "{n} snaps {his} fingers at you", pick({ "You. Here. Now.", "Did I say you could wander off? Come here.", "I want you at my side. Don't make me say it twice.",
					"Stop wasting your time on them. You're with me." }), "Go to {him}", "In a moment", "Ignore {him}" };
				if (act == "neglect") return { "{n} is waiting for you - and not patiently", pick({ "Days. You left me waiting for days. Do you know who you're dealing with?",
					"You forget your place. You come back to ME - not whenever it suits you." }), "It won't happen again", "I had things to do", "Don't order me around" };
				if (act == "claim") return { "{n} has made a decision", pick({ "You've been chasing me long enough. I've decided: you're mine. Don't make me regret it.",
					"I've chosen you. Most would kill for that. Say yes." }), "Yes", "Give me time", "No" };
				if (act == "npc_propose") return { "{n} has made another decision", pick({ "We'll marry. I've decided. You'll thank me for it.", "You'll be my husband - or no one's. Well?" }), "Yes", "Not yet", "No" };
				if (act == "kiss") return { "{n} grabs you by the collar", pick({ "You're mine. Come here.", "Hold still. I'm taking what's mine." }), "Kiss {him}", "Not now", "Push {him} away" };
				if (act == "sex") return { "{n} looks at you like a prize", pick({ "Tonight you're mine. Come.", "You'll do as I say tonight. Come." }), "Follow {him}", "Later", "No" };
				if (act == "date_invite") return { "{n} informs you of your evening", pick({ "Tonight you're taking me out. I've already chosen the place. Be on time.", "I expect you tonight. Don't disappoint me." }), "I'll be there", "Another time", "No" };
			}
			if (TakesLead(a)) {   // (1.1) Commanding: no asking - she tells you
				if (act == "kiss") return { "{n} pulls you close", pick({ "Come here. I'm not asking.", "Enough talk.", "Hold still." }), "Kiss {him}", "Not now", "Push {him} away" };
				if (act == "hands") return { "{n} takes your hand", pick({ "You're walking with me.", "Give me your hand. Don't argue." }), "Let {him}", "Not now", "Pull away" };
				if (act == "embrace") return { "{n} pulls you into {his} arms", pick({ "Come here. You look like you need this.", "Stay. That's an order." }), "Stay", "Not now", "Pull free" };
				if (act == "hug") return { "{n} grabs you in a hug", pick({ "Come here, you.", "Don't make that face. Come here." }), "Hug", "Not now", "Pull free" };
				if (act == "sex") return { "{n} takes you by the hand", pick({ "You're coming with me. Now.", "I've waited long enough. Come.", "No more waiting. You're mine tonight." }), "Follow {him}", "Later", "No" };
				if (act == "date_invite") return { "{n} has made plans for you", pick({ "Tonight. You and me. I've already picked the place.", "I'm taking you out tonight. Don't be late.", "Clear your evening. You're spending it with me." }), "I'll be there", "Another time", "No" };
			}
			if (act == "claim") return { "{n} stands right in front of you", pick({ "I'm done waiting for you to say it. You're mine - and I'm yours. Agreed?",
					"I don't do this halfway. I want you, all of you. Say yes.", "Everyone in Skyrim can see it. Let's stop pretending. Be mine." }), "Yes", "Give me time", "No" };
			if (act == "npc_propose") return { "{n} has a question for you", pick({ "I've faced worse than this. Marry me. Say yes.",
					"I want you at my side for good. I'm asking you to marry me.", "No speeches. Will you marry me or not?" }), "Yes, I will", "Not yet", "No" };
			if (act == "sit_comfort") return { "{n} looks at you with worry", pick({ "You look worn out, love. Come here... let me hold you for a while.", "You've been carrying too much. Put it down for a moment. Come.", "Hey. Breathe. I'm here." }), "Let {him} hold you", "Just talk", "I'm fine" };
			if (act == "sit_drink") return { "{n} waves the innkeeper over", pick({ "Let me buy you a drink. You look like you need one.", "Sit with me a while - this round is on me.", "Another mead? My treat." }), "Gladly", "Just one, then", "Not tonight" };
			if (act == "sit_rain") return { "{n} pulls you under {his} cloak", pick({ "Come here, you're soaking wet. You'll catch your death.", "Gods, you're freezing. Come closer.", "Share the cloak with me. I don't bite. Much." }), "Huddle close", "I'm fine", "Step away" };
			if (act == "sit_sunset") return { "{n} stops and looks at the sky", pick({ "Look at that sky... Have you ever seen anything so beautiful? Well. Maybe one thing.", "Stay a moment. Just you and me and the sunset.", "Days like this, I forget there's a war at all." }), "Kiss {him}", "Enjoy the view", "Walk on" };
			if (act == "sit_room") return { "{n} has rented a room", pick({ "I took a room upstairs. Don't make me sleep alone tonight.", "The innkeeper gave me a key... and a wink. Shall we?", "I've had enough ale to be brave. Come upstairs with me." }), "Follow {him}", "Not tonight", "No" };
			if (act == "sit_mara") return { "{n} takes your hand before the altar", pick({ "Mara's temple... Do you ever think about it? About us, standing here?", "They say Mara blesses those who love truly. Do you think she'd bless us?" }), "Ask {him} to marry you", "Someday", "Don't" };
			if (act == "kiss") return { "{n} wants to kiss you", pick({ "Come here… just one kiss.", "I can't wait any longer.", "May I?" }), "Kiss", "Not now", "Turn away" };
			if (act == "hands") return { "{n} reaches for your hand", pick({ "Walk with me a little?", "Can I... hold your hand? Just for a while.", "Give me your hand. No reason." }), "Take {his} hand", "Not now", "Pull away" };
			if (act == "embrace") return { "{n} wants to be close to you", pick({ "Hold me. Just for a moment.", "Come here. I missed this.", "Don't say anything. Just stay." }), "Hold {him}", "Not now", "Turn away" };
			if (act == "carry") return { "{n} looks at you with a grin", pick({ "Carry me. I'm serious. My feet are killing me.", "Bet you can't lift me.", "Sweep me off my feet - literally." }), "Pick {him} up", "Not now", "No" };
			if (act == "hug") return { "{n} wants to hold you", pick({ "Come here, you.", "I could really use a hug right now.", "Let me hold you." }), "Hug", "Not now", "Turn away" };
			if (act == "strip") return { "{n} lets {his} clothes fall", pick({ "Like what you see? Then come here.", "I'm done waiting. Your turn.",
					"Don't just stare... Touch me.", "I thought I'd save you the trouble of asking." }), "Take {him}", "Not now", "Get dressed" };
			if (act == "sex") return { "{n} wants to be intimate with you", pick({ "I want you. Now.", "Come with me… I can't bear it any longer.", "We're alone. What are we waiting for?" }), "Yes", "Later", "No" };
			if (act == "gift") return { "{n} has something for you", pick({ "I was thinking of you. Here.", "For you. Just because.", "I have a little something for you." }), "Accept", "Thanks, keep it", "" };
			if (act == "confess") return { "{n} has something to tell you", pick({ "I can't keep it to myself any longer. I love you. I want to be with you - if you'll have me.",
					"All this time on the road with you... I fell for you. I think I always knew. Do you feel it too?",
					"Every time you walk into danger, my heart stops. I love you. There, I said it." }), "I feel the same", "I need time", "I don't feel that way" };
			if (act == "worry") return { "{n} rushes to your side", pick({ "Gods, I thought I'd lost you! Don't you ever do that to me again!", "You're bleeding... Let me see. I was so worried about you.",
					"Never again. Do you hear me? Never again." }), "Hold {him}", "I'm fine", "Leave it" };
			if (act == "neglect") return { "{n} wants to talk", pick({ "You disappear for days without a word. Am I even important to you?", "I sit here waiting while you're off somewhere. Do you even think of me?" }),
					"I'm sorry - you are", "I had things to do", "Don't make a scene" };
			if (act == "reunion") return { "{n} missed you!", pick({ "There you are! I missed you so much.", "At last! I thought of you every single day." }), "Take {him} in your arms", "A quick hello", "Turn away" };
			if (act == "confront") return { "{n} confronts you", pick({ "I saw you. Tell me the truth.", "Who was that? And what does that make me?", "Do you think I'm blind?" }), "Apologize", "I love you both", "That's none of your business" };
			if (act == "admire_approach") return { "{n} approaches you", pick({ "Forgive me… I've noticed you more than once. Do you have a moment?", "I've wanted to speak to you for a long time.", "One doesn't often see someone like you around here." }), "Flirt back", "Chat kindly", "Not interested" };
			if (act == "proposition") return { "{n} whispers to you", pick({ "I can't stop thinking about you. Meet me tonight – no one needs to know.", "Tonight. Just the two of us. Say yes.", "I know this is mad… but I want you. In secret." }), "I'll be there", "Another time", "No" };
			if (act == "date_invite") return { "{n} wants to meet you", pick({ "Are you free tonight? I know just the place…", "Let's have some time just for us tonight." }), "Gladly", "Not tonight", "No" };
			if (act == "bed_join") return { "{n} sees you lying in bed", pick({ "Is there room for me?", "Move over a little… I'm cold.", "May I join you?" }), "Come here (cuddle)", "Come here (more...)", "Not tonight" };
			if (act == "meet_arrived") {
				const bool home = g_rdv.type == kRdvHome;
				return { "{n} has been waiting for you", home ? pick({ "There you are. Come in – quickly and quietly.", "I was afraid you wouldn't come." }) : pick({ "There you are… come, no one can see us here.", "I thought you weren't coming." }),
					"Be with {him}", "Just talk and kiss", "Not after all" };
			}
			if (act == "sleep_after") return { "Fall asleep together?", pick({ "Stay with me tonight.", "Let's just lie here like this…" }), "Fall asleep together", "Just lie here a while", "Get up" };
			if (act == "sleep_cuddle") return { "Sleep side by side?", pick({ "Come, let's sleep.", "I'm tired… and I want to wake up next to you." }), "Fall asleep together", "More...", "Get up" };
			(void)r;
			return { "{n}", "", "Yes", "Later", "No" };
		}

		void OnPromptAnswer(const char* arg)
		{
			std::string ans = arg ? arg : "t";
			SKSE::GetTaskInterface()->AddUITask([ans] {
				promptOpen = false;
				BlockActivate(false);
				DialogCamEnd();
				if (prisma && prisma->IsValid(promptView)) { prisma->Unfocus(promptView); prisma->Hide(promptView); }
				SKSE::GetTaskInterface()->AddTask([ans] {
					auto a = RE::TESForm::LookupByID<RE::Actor>(promptActor);
					const std::string act = promptAction;
					const std::string answer = ans == "t" ? "x" : ans;
					spdlog::info("prompt {} {} -> {}", a ? Name(a) : "?", act, answer);
					// you answered while she was still talking: she breaks off, as in Skyrim's own dialogue - her reply
					// or the kiss / scene that follows starts cleanly instead of under her last sentence
					StopSpeech(a);
					if (a) PromptAnswered(a, act, answer);
					SendEvent("HB_Prompt", act + ":" + answer, 0, a);
				});
			});
		}

		// (1.2.7) Magelight loads the HUD page only when it is first shown. A subtitle sent in that same moment was lost, so
		// the first spoken line after starting the game had no text. Lines wait until the page says it is loaded.
		bool hudLoaded = false;
		std::vector<std::string> hudQueue;
		void HudFlush()   // UI thread
		{
			hudLoaded = true;
			for (auto& js : hudQueue) if (prisma && prisma->IsValid(hudView)) prisma->Invoke(hudView, js.c_str());
			if (!hudQueue.empty()) spdlog::info("hud loaded: {} held line(s) shown", hudQueue.size());
			hudQueue.clear();
		}
		void OnPageLog(const char* m)
		{
			spdlog::info("page: {}", m ? m : "");
			if (m && std::string_view(m) == "hud loaded") SKSE::GetTaskInterface()->AddUITask([] { HudFlush(); });
		}

		// Magelight only: our view lost the UI mode without us closing it (a save loaded, its toggle key, another mod)
		void OnFocusLost(PrismaView v)
		{
			if (v == menuView && menuOpen) SKSE::GetTaskInterface()->AddUITask([] { DoClose(); });
			else if (v == promptView && promptOpen) OnPromptAnswer("t");
		}

		void EnsureHud()
		{
			if (!prisma || !hudReady || hudShown) return;
			hudShown = true;
			prisma->Show(hudView);
			if (prisma->IsMagelight())   // safety net: should the page never report, the held lines go out after 3 s anyway
				std::thread([] { std::this_thread::sleep_for(std::chrono::seconds(3)); SKSE::GetTaskInterface()->AddUITask([] { if (!hudLoaded) HudFlush(); }); }).detach();
		}

		void HudRun(const std::string& js)   // UI thread
		{
			EnsureHud();
			if (!hudLoaded && prisma->IsMagelight()) {
				if (hudQueue.size() < 12) hudQueue.push_back(js);
				return;
			}
			if (prisma->IsValid(hudView)) prisma->Invoke(hudView, js.c_str());
		}

		// ---------------------------------------------------------- input
		// SKSE / SkyUI key codes: 0-255 keyboard (DirectInput), 256-265 mouse, 266-281 gamepad
		int GamepadMaskOf(int code)
		{
			if (code >= 266 && code <= 275) return 1 << (code - 266);       // D-pad, Start, Back, sticks, shoulders
			if (code >= 276 && code <= 279) return 0x1000 << (code - 276);  // A B X Y
			return 0;
		}

		int padMask()
		{
			if (const int c = Cfg("padCode"); c >= 266) return GamepadMaskOf(c);
			switch (Cfg("padButton")) {
			case 1: return 0x0002;
			case 2: return 0x0001;
			case 3: return 0x0040;
			case 4: return 0x0080;
			case 5: return 0x0020;
			default: return 0;
			}
		}
		bool padFired = false;
		int stickY = 0, stickX = 0;
	}

	void Init()
	{
		UiHost::Instance() = &host;
		if (!host.Init(&OnFocusLost)) { spdlog::warn("Neither Magelight UI nor Prisma UI is installed - Herzensband menus are unavailable"); return; }
		prisma = &host;
		const bool ml = host.IsMagelight();
		// Prisma: views start shown, hide them once loaded. Magelight: they start hidden and must not be hidden on load
		// (the page may load only when we first show it, and the player may already have opened it)
		menuView = prisma->CreateView("menu.html", [](PrismaView v) { if (!prisma->IsMagelight()) prisma->Hide(v); menuReady = true; spdlog::info("menu view ready"); }, ViewKind::Menu);
		if (!ml) prisma->Hide(menuView);
		prisma->RegisterJSListener(menuView, "hbSend", OnCommand);
		prisma->RegisterJSListener(menuView, "pageLog", OnPageLog);
		promptView = prisma->CreateView("prompt.html", [](PrismaView v) { if (!prisma->IsMagelight()) prisma->Hide(v); promptReady = true; spdlog::info("prompt view ready"); }, ViewKind::Prompt);
		if (!ml) prisma->Hide(promptView);
		prisma->RegisterJSListener(promptView, "hbAnswer", OnPromptAnswer);
		prisma->RegisterJSListener(promptView, "pageLog", OnPageLog);
		hudView = prisma->CreateView("hud.html", [](PrismaView v) {
			hudReady = true;
			if (!prisma->IsMagelight()) prisma->Hide(v);
			spdlog::info("hud view ready");
		}, ViewKind::Hud);
		if (!ml) prisma->Hide(hudView);
		prisma->RegisterJSListener(hudView, "pageLog", OnPageLog);
		prisma->SetOrder(hudView, 0);
		prisma->SetOrder(promptView, 5);
		prisma->SetOrder(menuView, 10);
		if (host.ReadyOnCreate() && menuView && promptView && hudView) menuReady = promptReady = hudReady = true;
	}

	// (1.2.7) Nexus report: the first spoken line after starting the game had sound but no subtitle - the HUD layer was
	// first shown in the same moment the line was sent. Now it is shown as soon as a save is loaded.
	void ShowHudEarly()
	{
		if (auto t = SKSE::GetTaskInterface()) t->AddUITask([] { EnsureHud(); });
	}

	std::string DebugPage(const std::string& pg, RE::FormID who)
	{
		std::scoped_lock l(Lock());
		const auto oldPage = page; const auto oldPerson = person;
		page = pg; person = who;
		auto json = Build();
		page = oldPage; person = oldPerson;
		return json;
	}
	// (1.4) self-test of the camera zoom after our menu: 0 third person, 1 zoom 0.6, 2 open (dialogue camera), 3 close, 4 read, 5/6 legacy off/on
	// (1.4) self-test: another view takes the focus from our open menu (as another mod's menu on the same key did)
	std::string FocusTest(int step)
	{
		if (!prisma) return "no host";
		if (step == 1 && prisma->IsValid(promptView)) { prisma->Show(promptView); prisma->Focus(promptView, false); }
		if (step == 2 && prisma->IsValid(promptView)) { prisma->Unfocus(promptView); prisma->Hide(promptView); }
		auto cm = RE::ControlMap::GetSingleton();
		return std::format("menu {} focus {} prompt focus {} activate {} any focus {}", static_cast<bool>(menuOpen), prisma->HasFocus(menuView), prisma->HasFocus(promptView),
			cm ? cm->IsActivateControlsEnabled() : false, prisma->AnyFocus());
	}

	std::string CamTest(RE::Actor* a, int step)
	{
		auto cam = RE::PlayerCamera::GetSingleton();
		switch (step) {
		case 0: if (cam) cam->ForceThirdPerson(); return "";
		case 1: if (auto t = ThirdState(cam)) { t->targetZoomOffset = t->currentZoomOffset = 0.6f; t->savedZoomOffset = 0.1f; } return "";
		case 7: if (a) OpenTalk(a); return "";
		case 8: CloseMenu(); return "";
		case 9: if (auto ui = RE::UI::GetSingleton()) ++ui->numPausesGame; return "";   // a pause without a Skyrim menu (as a web menu makes)
		case 10: if (auto ui = RE::UI::GetSingleton(); ui && ui->numPausesGame) --ui->numPausesGame; return "";
		case 2: if (a) DialogCamStart(a); return dcam.active ? "on" : "off";
		case 3: DialogCamEnd(); return "";
		case 5: g_camLegacy = false; return "";
		case 6: g_camLegacy = true; return "";
		default: break;
		}
		auto t = ThirdState(cam);
		const float fov = cam ? cam->GetRuntimeData2().worldFOV : 0.0f;
		return t ? std::format("{:.2f} {:.2f} {:.2f} fov {:.0f}", t->targetZoomOffset, t->currentZoomOffset, t->savedZoomOffset, fov) : std::format("not third, fov {:.0f}", fov);
	}
	std::string ViewState()
	{
		return std::string("ui=") + (prisma ? prisma->Name() : "none") + " menu=" + (menuReady ? "1" : "0") + " prompt=" + (promptReady ? "1" : "0") + " hud=" + (hudReady ? "1" : "0") +
		       " menuOpen=" + (menuOpen ? "1" : "0") + " promptOpen=" + (promptOpen ? "1" : "0");
	}
	bool Ready() { return prisma && menuReady; }
	void DebugCommand(const std::string& c) { OnCommand(c.c_str()); }   // test: as if the page had sent it
	bool MenuOpen() { return menuOpen; }
	bool PromptOpen() { return promptOpen; }

	static std::vector<RE::ControlMap::UEFlag> g_locked;   // what BlockActivate took (only what was free before)
	static std::vector<RE::ControlMap::UEFlag> g_lockedAtScene;   // (1.2.6) ours were still taken when an OStim scene began
	// (1.3) what we gave back last, and when: OStim starts its scene ~0.5 s after the yes - before our give-back (600 ms later)
	// and before Heartbound hears of the scene. OStim then saw E locked and locked it again at the scene's end.
	static std::vector<RE::ControlMap::UEFlag> g_lastGiven;
	static std::chrono::steady_clock::time_point g_lastGivenAt{};

	// (1.2.6) Nexus: after a hug, E did nothing any more - until the quick dialogue was opened and closed again.
	// The hug was picked in our menu, and OStim's scene began within the 0.6 s before we give Activate back. The game
	// remembers the controls as they are when the scene begins and puts them back like that when it ends: Activate off
	// again, though we had long given it back. So: what we still held at the start of a scene comes back after it.
	void SceneControls(bool started)
	{
		if (started) {
			g_lockedAtScene = g_locked;
			if (std::chrono::steady_clock::now() - g_lastGivenAt < std::chrono::seconds(4))   // (1.3) given back just before the scene
				for (auto f : g_lastGiven)
					if (std::find(g_lockedAtScene.begin(), g_lockedAtScene.end(), f) == g_lockedAtScene.end()) g_lockedAtScene.push_back(f);
			return;
		}
		if (g_lockedAtScene.empty()) return;
		auto want = std::make_shared<std::vector<RE::ControlMap::UEFlag>>(std::move(g_lockedAtScene));
		g_lockedAtScene.clear();
		std::thread([want] {
			for (int ms : { 1500, 3000 }) {   // the game puts them back a moment after the scene; look twice
				std::this_thread::sleep_for(std::chrono::milliseconds(ms));
				SKSE::GetTaskInterface()->AddTask([want] {
					auto cm = RE::ControlMap::GetSingleton();
					if (!cm || promptOpen || menuOpen || inScene) return;
					int n = 0;
					for (auto f : *want)
						if (!cm->AreControlsEnabled(f) && std::find(g_locked.begin(), g_locked.end(), f) == g_locked.end()) { cm->ToggleControls(f, true, false); ++n; }
					if (n) spdlog::info("controls back after the scene: {} (activate now {})", n, cm->IsActivateControlsEnabled());
				});
			}
		}).detach();
	}

	// (1.4, Nexus) with a controller, the A that picks "Chat", "Compliment", "Flirt" could open Skyrim's own dialogue
	// with the same person a moment later (seen in a big load order). That dialogue opened while our lock still held
	// the menus and fighting - the give-back came while it was open, and when it closed the game put back the controls
	// as they were when it opened: Tab, the inventory, magic, drawing the weapon gone until "enableplayercontrols".
	// So, as after an OStim scene: what we held (or gave back just before) comes back once that dialogue is gone.
	bool testPadLocks = false;
	static constexpr bool kMenuFix = true;   // (1.4) false only to see the old behaviour in the self-test
	static std::vector<RE::ControlMap::UEFlag> g_lockedAtMenu;
	void MenuControls(bool opened)
	{
		if (!kMenuFix) return;
		if (opened) {
			g_lockedAtMenu = g_locked;
			if (std::chrono::steady_clock::now() - g_lastGivenAt < std::chrono::seconds(4))
				for (auto f : g_lastGiven)
					if (std::find(g_lockedAtMenu.begin(), g_lockedAtMenu.end(), f) == g_lockedAtMenu.end()) g_lockedAtMenu.push_back(f);
			if (!g_lockedAtMenu.empty()) spdlog::info("skyrim dialogue opened while Heartbound held {} control(s) - they come back after it", g_lockedAtMenu.size());
			return;
		}
		if (g_lockedAtMenu.empty()) return;
		auto want = std::make_shared<std::vector<RE::ControlMap::UEFlag>>(std::move(g_lockedAtMenu));
		g_lockedAtMenu.clear();
		std::thread([want] {
			for (int ms : { 300, 900 }) {   // the game restores them as the menu goes; look twice
				std::this_thread::sleep_for(std::chrono::milliseconds(ms));
				SKSE::GetTaskInterface()->AddTask([want] {
					auto cm = RE::ControlMap::GetSingleton();
					auto ui = RE::UI::GetSingleton();
					if (!cm || promptOpen || menuOpen || inScene || (ui && ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME))) return;
					int n = 0;
					for (auto f : *want)
						if (!cm->AreControlsEnabled(f) && std::find(g_locked.begin(), g_locked.end(), f) == g_locked.end()) { cm->ToggleControls(f, true, false); ++n; }
					if (n) spdlog::info("controls back after skyrim's dialogue: {} (menus {}, fighting {})", n, cm->AreControlsEnabled(RE::ControlMap::UEFlag::kMainFour), cm->IsFightingControlsEnabled());
				});
			}
		}).detach();
	}

	// while our question is open, Activate belongs to it; given back a moment after (the button is still down when it closes)
	void BlockActivate(bool block)
	{
		static std::atomic<int> gen{ 0 };
		// (1.2.4) only what we locked comes back, and only if it was free before: a quest's or another mod's lock stays.
		// Fighting and the main four are locked only with a controller (B / X answer there - not Skyrim's menu (B) or
		// drawing the weapon (X)). Toggling fighting with keyboard and mouse could leave the left hand unable to cast or block.
		auto& locked = g_locked;
		const int my = ++gen;
		if (block) {
			auto cm = RE::ControlMap::GetSingleton();
			if (!cm) return;
			std::vector<RE::ControlMap::UEFlag> want{ RE::ControlMap::UEFlag::kActivate };
			if (auto idm = RE::BSInputDeviceManager::GetSingleton(); testPadLocks || idm && idm->IsGamepadEnabled()) {
				want.push_back(RE::ControlMap::UEFlag::kMainFour);
				want.push_back(RE::ControlMap::UEFlag::kFighting);
			}
			for (auto f : want)
				if (std::find(locked.begin(), locked.end(), f) == locked.end() && cm->AreControlsEnabled(f)) {
					cm->ToggleControls(f, false, false);
					locked.push_back(f);
				}
			spdlog::info("controls locked: {} (activate now {}, fighting {})", locked.size(), cm->IsActivateControlsEnabled(), cm->IsFightingControlsEnabled());
			return;
		}
		std::thread([my] {
			std::this_thread::sleep_for(std::chrono::milliseconds(600));
			SKSE::GetTaskInterface()->AddTask([my] {
				if (gen != my || promptOpen || menuOpen || g_locked.empty()) return;
				if (auto cm = RE::ControlMap::GetSingleton())
					for (auto f : g_locked) cm->ToggleControls(f, true, false);
				spdlog::info("controls given back: {}", g_locked.size());
				g_lastGiven = g_locked;
				g_lastGivenAt = std::chrono::steady_clock::now();
				g_locked.clear();
			});
		}).detach();
	}

	// (1.2.2) Skyrim's own dialogue (someone greets you) or a scene took over: our menu / question closes. Left open,
	// it kept Activate, fighting and the menus locked and H did nothing (H waits until the menu is closed).
	void CloseForInterruption(const char* why)
	{
		const std::string w = why ? why : "";
		SKSE::GetTaskInterface()->AddUITask([w] {
			if (menuOpen) { spdlog::info("menu closed: {}", w); DoClose(); }
			if (promptOpen) { spdlog::info("question closed: {}", w); OnPromptAnswer("t"); }
		});
	}

	static void Open()
	{
		if (!Ready()) {
			SendEvent("HB_Notify", "Heartbound: Magelight UI or Prisma UI is missing, or the menu is not ready yet.", 0, nullptr);
			return;
		}
		menuOpen = true;
		BlockActivate(true);   // the quick dialogue keeps the world running: A picks in our menu, it must not also open Skyrim's dialogue
		// (1.2) opened by holding Activate: the page ignores E until it is let go (the held key would choose "Chat" at once)
		const std::string js = std::string("if(window.hbHold)hbHold(") + (activateHoldFired ? "true" : "false") + ");" +
			("setLang(" + (LangActive() ? LangPageWords() : std::string("{}")) + ");") + "render(" + Build() + ");";
		SKSE::GetTaskInterface()->AddUITask([js] {
			if (!prisma->IsValid(menuView)) return;
			prisma->Show(menuView);
			prisma->Invoke(menuView, js.c_str());
			// the quick dialogue keeps the world running, like Skyrim's dialogue; (1.2.8) the H menu too if the player wants it
			prisma->Focus(menuView, !talkSession && Cfg("menuPause"));
		});
		// (1.4) Nexus: another mod's menu on the same key opened together with ours and took the focus (Prisma UI focuses
		// one view at a time). When it closed, our menu stayed on screen without the focus - no key reached it, the game
		// had to be killed. Now: our menu open but no longer focused (and no question of ours in front) = someone else
		// took over, so ours closes and gives everything back. Magelight reports this itself (OnFocusLost).
		static std::atomic<int> focusGen{ 0 };
		const int my = ++focusGen;
		std::thread([my] {
			auto lost = std::make_shared<std::atomic<int>>(0);
			std::this_thread::sleep_for(std::chrono::milliseconds(700));
			for (int i = 0; i < 100000 && focusGen == my && menuOpen; ++i) {
				SKSE::GetTaskInterface()->AddUITask([my, lost] {
					if (focusGen != my || !menuOpen || !prisma || prisma->IsMagelight() || !prisma->IsValid(menuView)) return;
					if (promptOpen || prisma->HasFocus(menuView)) { *lost = 0; return; }
					if (++*lost >= 2) {
						*lost = 0;
						spdlog::info("menu closed: another menu took the focus");
						DoClose();
					}
				});
				std::this_thread::sleep_for(std::chrono::milliseconds(300));
			}
		}).detach();
	}

	void OpenMain()
	{
		std::scoped_lock l(Lock());
		talkSession = false;
		page = "main";
		history.clear();
		person = 0;
		Open();
	}

	bool TalkingTo(RE::FormID id)
	{
		std::scoped_lock l(Lock());
		return (talkSession || !Cfg("menuPause")) && talkHeld && talkHeld == id;
	}

	void OpenTalk(RE::Actor* a)
	{
		std::scoped_lock l(Lock());
		GetRel(a);
		page = "talk";
		history.clear();
		person = a->GetFormID();
		talkSession = true;
		talkHeld = a->GetFormID();
		talkOpenedAt = std::chrono::steady_clock::now();
		SendEvent("HB_Initiative", "talk_hold", 0.0f, a);
		RE::FormID id = a->GetFormID();
		SKSE::GetTaskInterface()->AddTask([id] {
			auto t = RE::TESForm::LookupByID<RE::Actor>(id);
			auto pl = RE::PlayerCharacter::GetSingleton();
			if (!t || !pl) return;
			// she turns to you at once (as Skyrim's dialogue does), then the camera frames her - once, no following
			// she turns to you - unless she sits: then she stays seated, as in Skyrim, and only looks at you
			const bool seated = t->AsActorState() && t->AsActorState()->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal;
			if (!seated) {
				const auto d = pl->GetPosition() - t->GetPosition();
				t->SetHeading(std::atan2(d.x, d.y));
			}
			DialogCamStart(t);
		});
		Open();
	}

	bool SkyrimDialogueOpened(RE::Actor* a)
	{
		const auto since = std::chrono::duration<double>(std::chrono::steady_clock::now() - talkOpenedAt).count();
		// (1.4) the A that picked in our menu went on to Skyrim: its dialogue with the same person, right after - closed
		const auto sinceClose = std::chrono::duration<double>(std::chrono::steady_clock::now() - menuClosedAt).count();
		if (kMenuFix && a && !menuOpen && sinceClose < 0.8 && a->GetFormID() == menuClosedWith) {
			spdlog::warn("skyrim dialogue opened with {} {:.2f} s after a pick in our menu - the A slipped through, closing it", Name(a), sinceClose);
			menuClosedAt = {};
			if (auto q = RE::UIMessageQueue::GetSingleton()) q->AddMessage(RE::DialogueMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide, nullptr);
			return true;
		}
		if (!a || since > 1.5 || a->GetFormID() != talkHeld && a->GetFormID() != person) return false;
		spdlog::warn("skyrim dialogue opened with {} {:.2f} s after the quick dialogue - the Activate release slipped through, closing it", Name(a), since);
		talkReopen = a->GetFormID();
		talkOpenedAt = {};   // once per hold
		if (auto q = RE::UIMessageQueue::GetSingleton()) q->AddMessage(RE::DialogueMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide, nullptr);
		return true;
	}

	void SkyrimDialogueClosed()
	{
		const RE::FormID id = talkReopen;
		talkReopen = 0;
		if (!id) return;
		SKSE::GetTaskInterface()->AddUITask([id] {
			auto a = RE::TESForm::LookupByID<RE::Actor>(id);
			if (!a) return;
			if (menuOpen) { BlockActivate(true); spdlog::info("quick dialogue with {} stayed open", Name(a)); return; }
			spdlog::info("quick dialogue with {} opened again", Name(a));
			OpenTalk(a);
		});
	}

	void OpenPerson(RE::Actor* a)
	{
		std::scoped_lock l(Lock());
		talkSession = false;
		GetRel(a);
		page = "person";
		history.clear();
		history.push_back("main");
		person = a->GetFormID();
		// (1.2.8) Nexus: the world keeps running in the menu - so she stands still and waits, as in the quick dialogue
		if (!Cfg("menuPause") && !a->IsDead() && a->GetPosition().GetDistance(P()->GetPosition()) < 700.0f) {
			talkHeld = a->GetFormID();
			SendEvent("HB_Initiative", "talk_hold", 0.0f, a);
		}
		Open();
	}

	void CloseMenu() { SKSE::GetTaskInterface()->AddUITask([] { DoClose(); }); }
	// (1.2.7) the language was switched in the game: an open menu is drawn again in the new one
	void LangChanged() { SKSE::GetTaskInterface()->AddUITask([] { if (menuOpen) Render(); }); }
	void Refresh() { if (menuOpen) Render(); }

	// (1.2.6) a menu closed: a dialogue camera that waited for it goes back now
	void GameMenuClosed()
	{
		SKSE::GetTaskInterface()->AddUITask([] {
			if (dcam.pending && !GameMenuOpen()) { spdlog::info("dialogue camera back after the menu"); DialogCamEnd(); }
		});
	}

	bool Ask(RE::Actor* a, const std::string& act)
	{
		// (1.2.6) Nexus freeze: she asked just as the inventory opened. In a game menu nobody asks anything - she tries again later
		if (GameMenuOpen()) {
			spdlog::info("ask held back: a game menu is open ({} '{}')", a ? Name(a) : "?", act);
			AI::SetBusy(false);
			return true;
		}
		if (auto p = RE::PlayerCharacter::GetSingleton(); a && p)
			spdlog::info("ask {} {} at distance {:.0f}{}", Name(a), act, a->GetPosition().GetDistance(p->GetPosition()),
				a->AsActorState() && a->AsActorState()->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal ? " (seated: she asks from her seat)" : "");
		// nobody asks you anything from across the room: she has to stand in front of you
		if (a && !InReach(a, 230.0f) && act != "bed_join" && !act.starts_with("sleep_")) {
			spdlog::info("ask held back: {} is too far away for '{}'", Name(a), act);
			AI::SetBusy(false);
			return true;   // handled - nothing happens, and above all nothing is answered for you
		}
		const int mode = Cfg("initMode");
		const bool tender = act == "hug" || act == "hands" || act == "embrace" || act == "carry" || act == "kiss" || act == "reunion" || act == "gift" || act == "worry";
		const bool choiceNeeded = act.starts_with("sit_") || act.starts_with("cling_") || act == "guilt_trip" || act == "strip" || act == "confess" || act == "claim" || act == "npc_propose" || act == "summon" || act == "neglect" || act == "confront" || act == "admire_approach" || act == "proposition" || act == "date_invite" || act == "meet_arrived" ||
		                          act == "sleep_after" || act == "sleep_cuddle" || act == "bed_join";
		if (!choiceNeeded && (mode == 2 || (mode == 1 && tender))) {
			if (act == "love_say" && a) PromptAnswered(a, act, "a");   // (1.1) no question asked: {he} simply says it
			return false;
		}
		if (!promptReady || !prisma) return false;
		const auto pt = PromptFor(a, act);
		// her opening words are heard - every question. The time to answer only starts once she
		// has finished speaking: a short timeout never runs out while she is still in the middle of her sentence.
		const float speech = Cfg("voice") ? Speak(a, pt.quote) : 0.0f;
		std::ostringstream o;
		o << "{\"name\":" << Q(Name(a)) << ",\"title\":" << Q(Fill(pt.title, a)) << ",\"quote\":" << Q(Fill(pt.quote, a)) << ",\"timeout\":" << Cfg("promptTimeout")
		  << ",\"speech\":" << speech << ",\"pad\":" << (lastPad ? "true" : "false") << ",\"options\":[";
		bool first = true;
		for (auto [k, lbl] : { std::pair{ "a", pt.a }, std::pair{ "x", pt.x }, std::pair{ "b", pt.b } }) {
			if (lbl.empty()) continue;
			o << (first ? "" : ",") << "{\"k\":\"" << k << "\",\"label\":" << Q(Fill(lbl, a)) << "}";
			first = false;
		}
		o << "]}";
		promptActor = a->GetFormID();
		promptAction = act;
		promptOpen = true;
		BlockActivate(true);   // A / E answers her question - it must not also open Skyrim's dialogue with her
		{
			// (1.2.2) safety: a question that never showed, or a page that never answered, must not keep the controls
			// locked for good (reported: stuck after an intimate scene). Well after its own time to answer.
			const int pg = ++promptGen;
			const int secs = Cfg("promptTimeout");
			const int wait = secs > 0 ? secs + static_cast<int>(speech) + 15 : 600;
			std::thread([pg, wait] {
				std::this_thread::sleep_for(std::chrono::seconds(wait));
				SKSE::GetTaskInterface()->AddTask([pg] {
					if (!promptOpen || promptGen != pg) return;
					spdlog::warn("question still open long after its time - closed, controls back");
					OnPromptAnswer("t");
				});
			}).detach();
		}
		// she speaks to you: the conversation view, as in Skyrim - camera on her face, she stands still before you
		if (act != "bed_join" && !act.starts_with("sleep_") && InReach(a, 300.0f)) {
			SendEvent("HB_Initiative", "prompt_lock", 0.0f, a);
			const RE::FormID pid = a->GetFormID();
			SKSE::GetTaskInterface()->AddTask([pid] { if (auto t = RE::TESForm::LookupByID<RE::Actor>(pid)) DialogCamStart(t); });
		}
		const std::string js = std::string("if(window.hbHold)hbHold(") + (activateHoldFired ? "true" : "false") + ");render(" + o.str() + ");";
		const int shownGen = promptGen;
		SKSE::GetTaskInterface()->AddUITask([js, shownGen] {
			if (!prisma->IsValid(promptView)) return;
			// (1.2.7) Nexus: "opened my favourites menu ... a suitor asked for a kiss - Magelight wouldn't let go of my
			// keyboard". A game menu that opened between the question and this moment (or a question already closed again):
			// never show or focus our page over it - the question closes, the keys stay Skyrim's.
			if (!promptOpen || promptGen != shownGen) return;
			if (GameMenuOpen()) { spdlog::info("question not shown: a game menu opened in the meantime"); OnPromptAnswer("t"); return; }
			prisma->Show(promptView);
			prisma->Invoke(promptView, js.c_str());
			// with a controller the buttons answer her (A / X / B are read directly) - no mouse pointer that swallows
			// the right stick and the camera. Only keyboard-and-mouse players get the pointer to click an answer.
			auto idm = RE::BSInputDeviceManager::GetSingleton();
			if (!(idm && idm->IsGamepadEnabled())) prisma->Focus(promptView, false);
		});
		return true;
	}

	void ShowToast(const std::string& text, int kind)
	{
		if (!Cfg("toasts") && kind != 4 && kind != 6) return;
		if (!prisma || !hudReady) { SendEvent("HB_Notify", text, 0, nullptr); return; }
		const std::string js = "toast(" + Q(text) + "," + std::to_string(kind) + "," + std::to_string(Cfg("toastPos")) + ");";
		SKSE::GetTaskInterface()->AddUITask([js] { HudRun(js); });
	}

	// ---------------------------------------------------------------- scene camera
	namespace
	{
		float FreeDistance(RE::bhkWorld* world, const RE::NiPoint3& from, const RE::NiPoint3& to)
		{
			if (!world) return (to - from).Length();
			const float s = RE::bhkWorld::GetWorldScale();
			RE::bhkPickData pd;
			pd.rayInput.from = RE::hkVector4(from.x * s, from.y * s, from.z * s, 0);
			pd.rayInput.to = RE::hkVector4(to.x * s, to.y * s, to.z * s, 0);
			pd.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);
			{
				RE::BSReadLockGuard lock(world->worldLock);
				world->PickObject(pd);
			}
			const float frac = pd.rayOutput.HasHit() ? pd.rayOutput.hitFraction : 1.0f;
			return (to - from).Length() * frac;
		}
	}

	namespace
	{
		int g_frameTries = 0;
		bool g_ownFree = false;
		bool g_camUsed = false;
		std::atomic<int> g_camGen{ 0 };   // (1.2.2) one per scene camera: retries of an ended scene stop
		// OStim's own "use free camera" (OStim.esp 0xDDE). When it is on, OStim switches the free camera on and off
		// itself - with a toggle. Heartbound toggling as well left the camera in tfc after the scene (reported).
		bool OStimFreeCamOn()
		{
			static RE::TESGlobal* g = nullptr;
			static bool looked = false;
			if (!looked) {
				looked = true;
				if (auto dh = RE::TESDataHandler::GetSingleton()) g = dh->LookupForm<RE::TESGlobal>(0xDDE, "OStim.esp");
			}
			return g && g->value >= 0.5f;
		}
	}

	// scene over (or POV wanted): leave the free camera Heartbound switched on
	void EndSceneCamera()
	{
		g_frameTries = 0;
		auto pc = RE::PlayerCamera::GetSingleton();
		if (g_ownFree && pc && pc->IsInFreeCameraMode()) pc->ToggleFreeCameraMode(false);
		if (g_ownFree) spdlog::info("camera: free camera off");
		g_ownFree = false;
		const int gen = ++g_camGen;   // retries still waiting belong to the scene that just ended: they stop
		if (!g_camUsed) return;
		g_camUsed = false;
		// (1.2.2) safety: the free camera still on a moment after the scene (reported: stuck in tfc until typed) - off
		std::thread([gen] {
			std::this_thread::sleep_for(std::chrono::milliseconds(2500));
			SKSE::GetTaskInterface()->AddTask([gen] {
				auto pc = RE::PlayerCamera::GetSingleton();
				if (gen != g_camGen || inScene || !pc || !pc->IsInFreeCameraMode()) return;
				pc->ToggleFreeCameraMode(false);
				spdlog::warn("camera: the free camera was still on after the scene - switched off");
			});
		}).detach();
	}
	// room for a dance or a carry: the two would otherwise spin through the counter, the barrels, the wall
	float FreeRoom(RE::Actor* npc)
	{
		auto p = RE::PlayerCharacter::GetSingleton();
		if (!p) return 200.0f;
		RE::NiPoint3 c = p->GetPosition();
		if (npc) c = (c + npc->GetPosition()) * 0.5f;
		auto cell = p->GetParentCell();
		auto world = cell ? cell->GetbhkWorld() : nullptr;
		if (!world) return 200.0f;
		float least = 200.0f;
		for (float h : { 35.0f, 80.0f }) {
			for (int k = 0; k < 12; ++k) {
				const float ang = k * 3.14159265f / 6.0f;
				// start outside the two bodies (or the ray only ever hits them)
				const RE::NiPoint3 from{ c.x + std::sin(ang) * 45.0f, c.y + std::cos(ang) * 45.0f, c.z + h };
				const RE::NiPoint3 to{ c.x + std::sin(ang) * 200.0f, c.y + std::cos(ang) * 200.0f, c.z + h };
				least = std::min(least, 45.0f + FreeDistance(world, from, to));
			}
		}
		return least;
	}

	static void FrameTry(RE::Actor* npc, int gen);
	void FrameScene(RE::Actor* npc)
	{
		g_frameTries = 0;
		g_camUsed = true;
		FrameTry(npc, ++g_camGen);
	}
	static void FrameTry(RE::Actor* npc, int gen)
	{
		if (gen != g_camGen || !inScene) return;   // (1.2.2) the scene is over (or framed anew): a late retry does nothing
		auto p = RE::PlayerCharacter::GetSingleton();
		auto pc = RE::PlayerCamera::GetSingleton();
		if (!p || !pc || !pc->currentState) return;
		if (pc->currentState->id != RE::CameraState::kFree) {
			if (g_frameTries >= 3 && !g_ownFree && !OStimFreeCamOn()) {   // OStim does not use a free camera: Heartbound does it
				pc->ToggleFreeCameraMode(false);
				g_ownFree = true;
				spdlog::info("camera: free camera on (Heartbound)");
			}
			if (++g_frameTries <= 12) {   // the free camera comes a moment after the scene starts
				const auto h = npc ? npc->CreateRefHandle() : RE::ActorHandle{};
				std::thread([h, gen] {
					std::this_thread::sleep_for(std::chrono::milliseconds(400));
					SKSE::GetTaskInterface()->AddTask([h, gen] { FrameTry(h.get().get(), gen); });
				}).detach();
			} else {
				spdlog::info("camera: not framed, camera state {} (no free camera)", static_cast<int>(pc->currentState->id));
				g_frameTries = 0;
			}
			return;
		}
		g_frameTries = 0;
		auto free = static_cast<RE::FreeCameraState*>(pc->currentState.get());
		RE::NiPoint3 target = p->GetPosition();
		if (npc) target = (target + npc->GetPosition()) * 0.5f;
		target.z += 55.0f;
		auto cell = p->GetParentCell();
		auto world = cell ? cell->GetbhkWorld() : nullptr;
		// the most open of 12 directions, camera a little above, looking down at the two
		float bestD = -1, bestA = 0;
		for (int k = 0; k < 12; ++k) {
			const float ang = k * 3.14159265f / 6.0f;
			// start the ray outside the two bodies, or it only ever hits them
			const RE::NiPoint3 from{ target.x + std::sin(ang) * 45.0f, target.y + std::cos(ang) * 45.0f, target.z + 18.0f };
			RE::NiPoint3 to{ target.x + std::sin(ang) * 230.0f, target.y + std::cos(ang) * 230.0f, target.z + 90.0f };
			const float d = 45.0f + FreeDistance(world, from, to);
			if (d > bestD + 1.0f) { bestD = d; bestA = ang; }
		}
		const float dist = std::clamp(bestD - 25.0f, 70.0f, 200.0f);
		const float f = dist / 230.0f;
		RE::NiPoint3 cam{ target.x + std::sin(bestA) * 230.0f * f, target.y + std::cos(bestA) * 230.0f * f, target.z + 90.0f * f };
		const RE::NiPoint3 d = target - cam;
		free->translation = cam;
		free->rotation.y = std::atan2(d.x, d.y);                                            // yaw
		free->rotation.x = -std::atan2(d.z, std::sqrt(d.x * d.x + d.y * d.y));              // pitch, positive looks down
		spdlog::info("camera framed after retries: dist {:.0f} angle {:.0f} (open {:.0f})", dist, bestA * 57.3f, bestD);
	}

	// Fable-style symbol above someone's head: heart, hearts, broken heart, cloud, question mark
	void Emote(RE::Actor* a, const char* mood)
	{
		const std::string m = mood ? mood : "";
		const Rel* fr = a ? FindRel(a->GetFormID()) : nullptr;
		const bool friendly = FriendlyOnly(a) && !(fr && fr->fwb && m == "blush");   // (1.1) friends - and anyone not drawn to you that way - show blue hearts
		const char* sym = m == "love" ? (friendly ? "fhearts" : "hearts") : (m == "blush" || m == "smile") ? (friendly ? "fheart" : "heart") : m == "sad" ? "broken" :
		                  (m == "angry" || m == "annoyed") ? "cloud" : m == "puzzled" ? "question" :
		                  (m == "disgust" || m == "disliked") ? "disgust" : (m == "fear" || m == "scared") ? "fear" : nullptr;
		if (sym) EmoteSym(a, sym);
	}

	void EmoteSym(RE::Actor* a, const char* sym)
	{
		if (!prisma || !hudReady || !a || !sym) return;
		const RE::FormID id = a->GetFormID();
		const std::string s = sym;
		SKSE::GetTaskInterface()->AddUITask([id, s] {
			auto actor = RE::TESForm::LookupByID<RE::Actor>(id);
			auto cam = RE::Main::WorldRootCamera();
			if (!actor || !cam || !actor->Is3DLoaded()) return;
			auto root = actor->Get3D();
			RE::NiAVObject* head = root ? root->GetObjectByName("NPC Head [Head]") : nullptr;
			RE::NiPoint3 pos = head ? head->world.translate : actor->GetPosition() + RE::NiPoint3(0, 0, 120);
			pos.z += 28.0f;
			float x = 0, y = 0, z = 0;
			const auto& rd = cam->GetRuntimeData();
			const auto& rd2 = cam->GetRuntimeData2();
			if (!RE::NiCamera::WorldPtToScreenPt3(rd.worldToCam, rd2.port, pos, x, y, z, 1e-5f) || z < 0 || x < 0 || x > 1 || y < 0 || y > 1) return;
			EnsureHud();
			char js[160];
			std::snprintf(js, sizeof(js), "emote('%s',%.4f,%.4f);", s.c_str(), x, 1.0f - y);
			if (prisma->IsValid(hudView)) prisma->Invoke(hudView, js);
		});
	}

	void SetGuide(const std::string& text)
	{
		if (!prisma || !hudReady) return;
		const std::string js = "guide(" + Q(Tr(text)) + ");";
		SKSE::GetTaskInterface()->AddUITask([js] { HudRun(js); });
	}

	void PadInput(const char* act)
	{
		const std::string a = act;
		SKSE::GetTaskInterface()->AddUITask([a] {
			static int logged = 0;
			if (logged < 40) { ++logged; spdlog::info("pad {} (menu {} prompt {})", a, static_cast<bool>(menuOpen), static_cast<bool>(promptOpen)); }
			// Escape from the keyboard comes this way too: it must not switch the question to controller buttons
			if (promptOpen && prisma->IsValid(promptView)) prisma->Invoke(promptView, ((lastPad ? "padInput('" : "act('") + a + "');").c_str());
			else if (menuOpen && prisma->IsValid(menuView)) prisma->Invoke(menuView, ("padInput('" + a + "');").c_str());
		});
	}

	void OnHotkey()
	{
		SKSE::GetTaskInterface()->AddTask([] {
			if (menuOpen || promptOpen) return;
			if (AwwwSceneActive()) return;   // (1.2.4) Awww's photo mode key (H by default) - its scene, not our menu
			if (inScene) {
				SendEvent("HB_Action", "camera", 0, nullptr);
				return;
			}
			auto ui = RE::UI::GetSingleton();
			if (!ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) || ui->IsMenuOpen(RE::Console::MENU_NAME)) return;
			RE::Actor* target = nullptr;
			if (auto pick = RE::CrosshairPickData::GetSingleton()) {
				auto ref = pick->GetActiveTarget().get();
				if (ref) target = ref->As<RE::Actor>();
			}
			if (target && IsRomanceable(target) && target->GetPosition().GetDistance(P()->GetPosition()) < 700.0f) OpenPerson(target);
			else OpenMain();
		});
	}

	// the person under the crosshair the quick dialogue may open on (hold E or the quick dialogue key)
	static RE::Actor* TalkTarget()
	{
		RE::Actor* target = nullptr;
		if (auto pick = RE::CrosshairPickData::GetSingleton())
			if (auto ref = pick->GetActiveTarget().get()) target = ref->As<RE::Actor>();
		auto ui = RE::UI::GetSingleton();
		if (target && !target->IsDead() && IsRomanceable(target) && ui && !ui->GameIsPaused() && !ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) &&
		    !ui->IsMenuOpen(RE::Console::MENU_NAME) && target->GetPosition().GetDistance(P()->GetPosition()) < 400.0f)
			return target;
		return nullptr;
	}

	void ProcessInput(RE::InputEvent* const* ev)
	{
		if (!ev) return;
		for (auto e = *ev; e; e = e->next) {
			const auto dev = e->GetDevice();
			if (e->AsButtonEvent() || e->AsThumbstickEvent()) {
				if (dev == RE::INPUT_DEVICE::kGamepad) lastPad = true;
				else if (dev == RE::INPUT_DEVICE::kKeyboard || dev == RE::INPUT_DEVICE::kMouse) lastPad = false;
			}
			if (auto ub = e->AsButtonEvent(); ub && ub->IsUp())
				if (auto ue = RE::UserEvents::GetSingleton(); ue && ub->QUserEvent() == ue->activate) {
					activateHoldFired = false;
					// (1.2) Activate let go: from now on E chooses in our pages again (while held it only repeats)
					if ((menuOpen || promptOpen) && prisma)
						SKSE::GetTaskInterface()->AddUITask([] {
							if (prisma->IsValid(menuView)) prisma->Invoke(menuView, "if(window.hbArm)hbArm();");
							if (prisma->IsValid(promptView)) prisma->Invoke(promptView, "if(window.hbArm)hbArm();");
						});
				}
			if (menuOpen || promptOpen) {
				// Prisma UI keeps Escape from the page (arrows and Enter reach it, Escape never does), so a keyboard player
				// could not leave the menu: Escape is read here and goes back a page / closes / answers "No", as the footer says.
				// Magelight hands Escape to the page itself (and ends its UI mode), so there it must not count twice.
				if (dev == RE::INPUT_DEVICE::kKeyboard) {
					if (auto kb = e->AsButtonEvent(); kb && kb->IsDown() && kb->GetIDCode() == 0x01 && prisma && !prisma->IsMagelight()) {
						spdlog::info("escape key -> back (Prisma keeps it from the page)");
						PadInput("b");
					}
					continue;
				}
				if (dev != RE::INPUT_DEVICE::kGamepad) continue;
				const char* act = nullptr;
				if (auto t = e->AsThumbstickEvent()) {
					if (!t->IsLeft()) continue;
					const int dy = t->yValue > 0.6f ? 1 : (t->yValue < -0.6f ? -1 : 0);
					const int dx = t->xValue > 0.6f ? 1 : (t->xValue < -0.6f ? -1 : 0);
					// held up / down scrolls on by itself, like any game menu: first step at once, then after 0.4 s every 0.11 s
					static auto stickSince = std::chrono::steady_clock::now(), stickLast = stickSince;
					const auto nowS = std::chrono::steady_clock::now();
					if (dy != 0 && dy != stickY) { act = dy > 0 ? "up" : "down"; stickSince = stickLast = nowS; }
					else if (dy != 0 && nowS - stickSince > std::chrono::milliseconds(400) && nowS - stickLast > std::chrono::milliseconds(110)) { act = dy > 0 ? "up" : "down"; stickLast = nowS; }
					else if (dx != 0 && dx != stickX) act = dx > 0 ? "right" : "left";
					stickY = dy;
					stickX = dx;
				} else if (auto hb = e->AsButtonEvent(); hb && hb->IsHeld() && !hb->IsDown() && (hb->GetIDCode() == 0x0001 || hb->GetIDCode() == 0x0002)) {
					// the d-pad held: the same auto-repeat
					static auto padLast = std::chrono::steady_clock::now();
					const auto nowP = std::chrono::steady_clock::now();
					if (hb->HeldDuration() > 0.4f && nowP - padLast > std::chrono::milliseconds(110)) { act = hb->GetIDCode() == 0x0001 ? "up" : "down"; padLast = nowP; }
				} else if (auto b = e->AsButtonEvent(); b && b->IsDown()) {
					switch (b->GetIDCode()) {
					case 0x0001: act = "up"; break;
					case 0x0002: act = "down"; break;
					case 0x0004: act = "left"; break;
					case 0x0008: act = "right"; break;
					case 0x1000: act = "a"; break;
					case 0x2000: act = "b"; break;
					case 0x4000: act = "x"; break;
					case 0x0010: case 0x0020: act = "b"; break;
					default: break;
					}
				}
				if (act) PadInput(act);
				continue;
			}
			auto b = e->AsButtonEvent();
			if (!b) continue;
			// hold the Activate button (E / A) on someone whose name shows under the crosshair: our menu instead of
			// Skyrim's dialogue. A short press stays the normal "Talk".
			if (auto ue = RE::UserEvents::GetSingleton(); ue && b->QUserEvent() == ue->activate) {
				bool& holdFired = activateHoldFired;
				if (b->IsUp()) { holdFired = false; }
				else if (b->IsDown()) { activateNeedsPress = false; activateDownAt = std::chrono::steady_clock::now(); }   // the first frame of a new press
				else if (Cfg("holdActivate") && !holdFired && !activateNeedsPress && b->IsPressed() && b->HeldDuration() >= 0.55f &&
				         std::chrono::steady_clock::now() - activateDownAt >= std::chrono::milliseconds(550)) {
					// (1.2.6) Nexus: "I long-press a target, then a short press opens the Heartbound menu instead of the normal dialogue".
					// After our menu Skyrim's HeldDuration for E could still count from the long press, so a quick tap read as held.
					// Now the press must really be 0.55 s long on our own clock, counted from its first frame.
					if (auto target = TalkTarget()) {
						holdFired = true;
						spdlog::info("activate held on {} - Heartbound menu (held {:.2f} s, skyrim says {:.2f} s)", Name(target),
							std::chrono::duration<double>(std::chrono::steady_clock::now() - activateDownAt).count(), b->HeldDuration());
						SKSE::GetTaskInterface()->AddUITask([target] { OpenTalk(target); });
					}
				}
			}
			// (1.2.6) the quick dialogue on a key of its own (MCM): one press on someone, E stays Skyrim's
			if (const int tc = Cfg("talkCode"); tc > 0 && b->IsDown()) {
				const int code = dev == RE::INPUT_DEVICE::kKeyboard ? static_cast<int>(b->GetIDCode())
				               : dev == RE::INPUT_DEVICE::kMouse   ? 256 + static_cast<int>(b->GetIDCode())
				               : dev == RE::INPUT_DEVICE::kGamepad && tc >= 266 && static_cast<int>(b->GetIDCode()) == GamepadMaskOf(tc) ? tc
				                                                    : -1;
				if (code == tc) {
					if (auto target = TalkTarget()) {
						spdlog::info("quick dialogue key on {} - Heartbound menu", Name(target));
						SKSE::GetTaskInterface()->AddUITask([target] { OpenTalk(target); });
						continue;
					}
					// nobody in front of you: the same key may still be Heartbound's menu key below
				}
			}
			// the free key from the MCM (keyboard, mouse or a controller button pressed once), else the list choice
			const int free = Cfg("keyCode");
			const int kcode = free > 0 ? free : HotkeyCode(Cfg("hotkey"));
			const int mine = dev == RE::INPUT_DEVICE::kKeyboard ? static_cast<int>(b->GetIDCode())
			               : dev == RE::INPUT_DEVICE::kMouse   ? 256 + static_cast<int>(b->GetIDCode())
			               : dev == RE::INPUT_DEVICE::kGamepad && free >= 266 && static_cast<int>(b->GetIDCode()) == GamepadMaskOf(free) ? free
			                                                    : -1;
			if (kcode && mine == kcode && b->IsDown()) {
				auto ui = RE::UI::GetSingleton();
				if (ui && !ui->IsMenuOpen(RE::Console::MENU_NAME) && !ui->GameIsPaused()) OnHotkey();
				continue;
			}
			if (dev == RE::INPUT_DEVICE::kGamepad) {
				const int mask = padMask();
				if (!mask || static_cast<int>(b->GetIDCode()) != mask) continue;
				if (b->IsUp()) { padFired = false; continue; }
				if (!padFired && b->IsPressed() && b->HeldDuration() >= Cfg("padHold") / 10.0f) {
					padFired = true;
					OnHotkey();
				}
			}
		}
	}
}

namespace HB
{
	void Toast(const std::string& text, int kind)
	{
		spdlog::info("toast[{}] {}", kind, text);
		UI::ShowToast(Tr(text), kind);   // (1.2) plain texts are translated here; texts with names in them were translated by Fill
	}
}
