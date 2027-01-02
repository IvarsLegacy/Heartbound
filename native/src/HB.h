// Herzensband - romance for OStim Standalone (private, Claude 2026-12-15)
// HerzensbandCore.dll owns the relationship data (SKSE co-save), all rules and chances, the NPC initiative
// scheduler, the Prisma UI pages and all input (keyboard + gamepad). Papyrus (HB_Main) only executes what needs
// the game's script API: OStim scenes, walking up to the player, facial expressions, the gift menu, time skip.
#pragma once
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <spdlog/spdlog.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <unordered_set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace HB
{
	constexpr int kVersion = 1;
	constexpr double kGiftCooldownDays = 1.0;   // (1.2) the same item to the same person counts again after one game day

	// ------------------------------------------------------------------ stages
	enum Stage : int
	{
		kStranger = 0,
		kAcquaint = 1,
		kFriend = 2,
		kSmitten = 3,   // "verliebt" - automatic stages end here
		kPartner = 4,
		kEngaged = 5,
		kMarried = 6
	};

	// ------------------------------------------------------------------ fixed traits (pure function of the form id)
	enum Pers : int
	{
		kShy = 0,
		kPassionate,
		kRomantic,
		kPlayful,
		kProud,
		kDevoted,
		kBold,         // forward, takes what she wants
		kInfatuated,   // hopelessly smitten - keeps trying, again and again
		kCommanding,   // (1.1) takes the lead: makes the first move, asks you out, proposes to you, leads in bed
		kDomineering,  // (1.1) dominant and demanding: does not court you - expects to be courted, admired and obeyed
		kClingy,       // (1.1) needs to hear it, again and again: "do you still love me?" - and now and then "I'm not getting on your nerves, am I?"
		kFickle,       // (1.1) falls fast - and loses interest just as fast when it gets dull; keep it exciting
		kAloof,        // (1.1) cool and distant: slow to thaw, rarely says it - but once {he} lets you in, utterly loyal
		kGuilt,        // (1.1) makes you feel guilty: "No, it's fine... I'm not important anyway."
		kPersCount,
		kPersRandom = kCommanding   // the dice pick among the first eight (unchanged since 1.0); Commanding comes from Proud/Bold and fixed profiles
	};
	enum GiftCat : int
	{
		kCatJewelry = 0,
		kCatFlowers,
		kCatFood,
		kCatBooks,
		kCatWeapons,
		kCatClothes,
		kCatPotions,
		kCatCount,
		kCatOther = 99
	};
	struct Traits
	{
		int pers = 0;
		int likes = 0;
		int dislikes = 1;
		int orient = 1;   // 0 hetero, 1 bi, 2 homo
		int libido = 50;  // 0..100
		int taste = 0;    // -15..15, personal liking of the player character
		bool poly = false;
	};

	// ------------------------------------------------------------------ dynamic relationship (stored in the co-save)
	// plain data, written as a block; new fields go to the end (the loader keeps defaults for missing bytes)
	struct Rel
	{
		float aff = 0.0f;
		float trust = 20.0f;
		float desire = 0.0f;
		float jeal = 0.0f;
		std::int32_t stage = 0;
		std::int32_t polyOverride = -1;   // -1 personality, 0 no, 1 accepts other partners
		bool initAllowed = true;
		bool initSexAllowed = true;
		bool likesKnown = false;
		bool affair = false;
		bool confrontPending = false;
		bool reunionPending = false;
		bool admirerDone = false;
		bool templeMarriage = false;
		double firstMet = -1.0;
		double lastTalk = -99.0;
		double lastCompliment = -99.0;
		double lastFlirt = -99.0;
		double lastGift = -99.0;
		double lastKiss = -99.0;
		double lastHug = -99.0;
		double lastIntimate = -99.0;
		double lastInit = -99.0;
		double lastSeen = -99.0;
		double lastDecay = -1.0;
		double lastHurt = -99.0;
		double lastNpcGift = -99.0;
		double lastPropose = -99.0;
		double lastAdmire = -99.0;
		std::int32_t giftDay = -1;
		std::int32_t giftsToday = 0;
		std::int32_t kisses = 0;
		std::int32_t hugs = 0;
		std::int32_t nights = 0;
		std::int32_t intimate = 0;
		std::int32_t gifts = 0;
		std::int32_t dates = 0;
		float giftValueRun = 0.0f;   // running gift (between GiftItem and GiftDone)
		std::int32_t giftBestCat = -1;
		std::int32_t giftCountRun = 0;
		double blockedUntil = -99.0;   // stood up: no more invitations until then
		double lastRejected = -99.0;
		std::int32_t stoodUp = 0;
		std::int32_t meetings = 0;
		// feelings that grow by themselves (time together, shared danger)
		bool secret = false;        // in love, but has not said it
		bool confessed = false;     // has told the player
		bool heartbroken = false;   // confession was rejected
		bool neglected = false;     // partner left alone for days
		double lastConfess = -99.0;
		double lastWorry = -99.0;
		float together = 0.0f;      // game hours spent together
		std::int32_t rejections = 0;
		bool movedOn = false;       // got over the player - romance is closed for good
		double lastDinner = -99.0;
		RE::FormID giftSpecial = 0;   // romantic gift in the current hand-over
		double healDay = -1.0;      // when the heartbreak is over
		bool friendzoned = false;   // "you're a dear friend" - romance much harder, maybe impossible
		float spark = 0.0f;         // attraction that grew over time (0..30)
		std::int32_t flirtFails = 0;
		// reserved: kept so saves keep their layout
		std::int32_t reserved0 = 0;      // bit per station that has happened at least once
		double reserved1 = -99.0;        // no new station before this game day
		bool reserved2 = false;        // she ended it (cold shoulder) - the mead talk can mend it
		std::int32_t reserved3 = -1;
		std::int32_t reserved4 = -1;
		// life together (Bond.cpp)
		float content = 70.0f;        // contentment as a partner: while high, love stays stable
		double partnerSince = -1e9;   // game day you became a couple; below -1e8: not set (game days can be few, so no -1)
		std::int32_t wishKind = 0;    // 0 none, 1 gift, 2 dinner, 3 time together, 4 a night together
		std::int32_t wishCat = -1;
		float wishBase = 0.0f;
		double wishUntil = -1.0;
		double lastWish = -99.0;
		bool wishMissed = false;
		std::int32_t annivDone = 0;   // monthly anniversaries already celebrated
		double annivDay = -1.0;
		bool annivGift = false;
		bool annivForgot = false;
		double lastLife = -99.0;
		float awayDays = 0.0f;        // how long you were gone before the last reunion
		std::int32_t mealDay = -1;    // household: a home-cooked meal once a day
		double lastIncome = -99.0;    // household: her share every few days
		// strangers: how often they have actually seen you (no love at first sight after ten minutes)
		std::int32_t sightings = 0;
		double lastSighting = -99.0;
		RE::FormID lastHair = 0;      // partners notice a new hairstyle
		// life together: 0 nothing, 1 follows you, 2 agreed to move in (follows you to her new home), 3 lives with you
		std::int32_t lifeState = 0;
		std::int32_t resSlot = -1;          // her resident slot in HB_LifeQuest (markers + packages)
		RE::FormID homeCell = 0;
		RE::FormID homeBed = 0;             // the bed you showed her (or the one she found)
		RE::FormID homeKitchen = 0;         // cooking pot / spit
		std::int32_t keepsJob = 0;          // 1 = 8-16 her own work, then home
		std::int32_t homeSetup = 0;         // 1 while you are showing her around
		bool outWithYou = false;            // she lives with you and is out with you now (not saved: after a load she is home again)
		double lastHomeGreet = -99.0;
		std::int32_t greetPending = 0;      // you just came home - she comes to you
		std::uint32_t workplace = 0;        // hash of a registered workplace (0 = none / her own job)
		float fear = 0.0f;                  // you hit her: 0..100, fades only very slowly - not to be fixed with a gift
		double lastHit = -99.0;
		std::int32_t hits = 0;
		std::int32_t leadOverride = -1;     // (1.1) who leads: -1 by nature, 0 you, 1 they
		double lastClaim = -99.0;           // (1.1) Commanding: when they last asked to make it official / proposed
		std::int32_t aaImported = 0;        // (1.1) taken over once as your lover from Amorous Adventures
		// (1.1) friendship - its own system: agreed by both, out of the romance (romance values frozen, not lost)
		std::int32_t friendMode = 0;        // 1 = you agreed to be friends
		std::int32_t fLevel = 0;            // 0 friend, 1 good friend, 2 close friend, 3 best friend
		float fBond = 0.0f;                 // friendship 0..100
		float fFrozenDesire = 0.0f;         // desire when the friendship began - back if it turns into more
		std::int32_t fwb = 0;               // best friends with benefits (both wanted it)
		std::int32_t fMore = 0;             // 1 = "let's talk another time" - {he} comes back to it
		double fMoreDay = -99.0;            // when {he} brings it up
		double fLastMore = -99.0;           // last "maybe you're more than a friend"
		double fStrainUntil = -99.0;        // the friendship is strained until then
		double fLastAsk = -99.0;            // last friendship offer / best-friend question
		double fLastAdvice = -99.0;         // last piece of advice / wingman word
		double fLastCare = -99.0;           // last time the friendship grew today
		float fCareToday = 0.0f;
		float fDeclinedBond = -1.0f;        // you said no when {he} asked "friends?": only after the friendship grows again will {he} ask again
		std::int32_t clingAsks = 0;         // (1.1) Clingy: how often {he} came to you since {he} last asked whether {he} gets on your nerves
		double clingQuietUntil = -99.0;     // you said "a little": {he} tries to give you space until then
		double lastLoveSay = -99.0;         // (1.1) "I just wanted to say: I love you"
		double lastNovel = -99.0;           // (1.1) Fickle: when you last did something new and exciting together
		bool fickleBored = false;           // (1.1) Fickle: {he} has noticed it's getting dull
		double lastDeclined = -99.0;        // (1.1) when you last said no to something {he} asked
		double lastGuilt = -99.0;           // (1.1) Guilt: when {he} last made you feel guilty
		std::int32_t guiltWins = 0;         // (1.1) Guilt: how often it worked - {he} learns
		std::uint8_t pers11 = 0;            // 1 = met in 1.1 or later (may have a new personality); 0/2 = known from a 1.0 save: keeps {his} 1.0 personality
		// (1.2) like Fable: the same thing again too soon does nothing - each item has its own cooldown per person
		std::uint32_t recentGift[8] = {};   // the last different things you gave {him}
		double recentGiftAt[8] = {};        // when (game days)
		std::int32_t giftFreshRun = 0;      // running gift: how many of the items count (not given too recently)
		std::int32_t awwwRank = -1;         // (1.2.4) the rank Heartbound gave {him} in Awww's relationship faction (-1 = none, Awww decides)
		// (1.2.4) OVirginity Reflowered: a first time together. The double comes first so the new fields start after the
		// old saved size (older saves stop at awwwRank plus padding - nothing old is read into them)
		double firstDay = -1.0;             // game day of your first time together, if it was a first for one of you
		std::uint8_t firstBits = 0;         // 1 = you were {his} first, 2 = {he} was your first
		std::uint8_t firstPending = 0;      // {his} words about it still to come after the scene
		std::uint8_t firstTalked = 0;       // {he} has talked about it since
		// (1.2.5) Fertility Mode Reloaded: a child together. Again a double first, so the new fields start after the 1.2.4 size
		double babyDay = -1.0;              // game day the child was conceived
		double babyBornDay = -1.0;          // game day it was born
		double babyCare = -99.0;            // last time {he} asked how you both are
		std::uint8_t babyState = 0;         // 0 none, 1 expecting, 2 born, 3 lost
		std::uint8_t babyWho = 0;           // 1 = {he} carries it, 2 = you carry it
		std::uint8_t babyNews = 0;          // {his} words about it still to come (see BabyPool)
		std::uint8_t children = 0;          // children you have together
		// (1.3) the voice you picked for {him} on {his} page (hash of the voice folder, 0 = automatic by {his} voice type).
		// 8 bytes, so it starts after the old saved size like the doubles above
		std::uint64_t voicePick = 0;
		// (1.3.1) a partnership that ends in Heartbound - however it ends - ends in the other mods too (see EndedHere).
		// Two int32 = 8 bytes after voicePick: older saves stop before them and read 0
		std::int32_t wasPartner = 0;        // seen as partner / engaged / married by the per-second pass
		std::int32_t wedSeen = 0;           // Skyrim's own marriage (PlayerMarriedFaction) taken over once - never again by itself
	};
	static_assert(std::is_trivially_copyable_v<Rel>);

	// an arranged meeting: the NPC picks place and time, the player only says yes or no
	enum RdvType : int
	{
		kRdvOutside = 0,   // at a house wall, at night
		kRdvHome = 1       // at the NPC's home, in bed
	};
	struct Rendezvous
	{
		RE::FormID actor = 0;
		RE::FormID spot = 0;         // wall reference (outside) or 0
		RE::FormID worldOrCell = 0;  // worldspace of the spot
		float x = 0, y = 0, z = 0;
		double start = -1.0;         // game time (days) the window opens
		double end = -1.0;
		std::int32_t type = 0;
		bool active = false;
		bool prepared = false;       // the NPC was sent to the spot
		bool met = false;
		bool affair = false;
		char place[96] = {};
		// (1.4) she may not make it (no way out of where she was): you came, so it is not your fault
		bool playerCame = false;     // you were at the spot during the window
		bool fetched = false;        // she was brought over once, unseen
		RE::FormID homeCell = 0;     // her home's interior (date at home)
		double cameAt = -1.0;
	};
	static_assert(std::is_trivially_copyable_v<Rendezvous>);

	// ------------------------------------------------------------------ settings (global file, shared by all saves)
	struct SettingDef
	{
		const char* key;
		const char* cat;
		const char* label;
		const char* help;
		int def;
		int min;
		int max;
		int step;
		std::vector<const char*> options;   // choice labels (index = value - min); empty: toggle (0/1) or number
		const char* unit = nullptr;          // number display, value / 10 when unit starts with '/'
	};
	const std::vector<SettingDef>& SettingDefs();
	int Cfg(std::string_view key);
	void SetCfg(std::string_view key, int value);
	void LoadSettings();
	void SaveSettings();

	// ------------------------------------------------------------------ model
	std::recursive_mutex& Lock();
	double Now();        // game days
	float Hour();        // 0..24
	int Today();
	Traits GetTraits(RE::Actor* a);
	// (1.1) "Prepare to uninstall": Heartbound stands still in this save (saved) until switched back on
	bool HBOff();
	void HBSetOff(bool off);
	std::vector<RE::Actor*> KnownActors();

	// famous women with fixed character and their own words
	struct SpecialProfile
	{
		RE::FormID base;
		const char* name;
		int pers, likes, dislikes, libido, orient;
		bool poly;
		const char* reunion;   // when you come back
		const char* confess;   // her confession
		const char* invite;    // a secret invitation (whisper) - nullptr: none
	};
	const SpecialProfile* FindSpecial(RE::Actor* a);
	// a character with lines of her own: her version of a generic line (tags like [giggles] removed); else the line itself
	std::string Persona(RE::Actor* a, const std::string& text);
	std::string StripTags(const std::string& s);
	// life together (Bond.cpp)
	void BondCare(RE::Actor* a, Rel& r, float amount);
	void BondDaily(RE::Actor* a, Rel& r, double absent, double day);
	void BondGift(RE::Actor* a, Rel& r, int cat, bool loved);
	void BondReunion(RE::Actor* a, Rel& r, const std::string& ans, double awayDays);
	bool BondMoment(RE::Actor* a, Rel& r);
	std::string BondJson(const Rel& r);
	void BondRested();
	void BondDebug(RE::Actor* a, const std::string& cmd);
	// the player's own scene choice per category (Scenes.cpp)
	const std::vector<std::pair<std::string, std::string>>& SceneCategories();
	void LoadSceneCatalog();
	std::string PickUserScene(const std::string& cat);
	int ChosenCount(const std::string& cat);
	int CandidateCount(const std::string& cat);
	void ToggleUserScene(const std::string& cat, const std::string& id);
	void ClearUserScenes(const std::string& cat);
	std::vector<std::tuple<std::string, std::string, std::string, bool>> SceneList(const std::string& cat);   // a night together: Lover's Comfort, like a vanilla marriage
	// her husband / his wife from the game's relationship data (not the player); nearby = loaded and within 2500 units
	RE::TESNPC* Spouse(RE::Actor* a, RE::Actor** nearby = nullptr);
	Rel* FindRel(RE::FormID id);
	Rel& GetRel(RE::Actor* a);   // creates (and imports vanilla state) on first contact
	std::vector<std::pair<RE::FormID, Rel*>> AllRels();
	bool IsFemale(RE::Actor* a);
	std::string Name(RE::Actor* a);
	bool IsRomanceable(RE::Actor* a);        // adult humanoid NPC, alive, not the player
	bool InterestAllowed(RE::Actor* a);      // settings + the NPC's own orientation
	void AmorousForget(RE::Actor* a, Rel& r);   // (1.3) "forget everything": out of the other mods' lover factions too
	void EndedHere(RE::Actor* a, Rel& r);       // (1.3.1) a partnership ended in Heartbound (any breakup): ends in the other mods too
	void ForgetEverything(RE::Actor* a);        // (1.3.1) "Forget everything" on {his} page - the whole reset, here and in the other mods
	bool AmorousLover(RE::Actor* a);   // lover in Amorous Adventures or OStim On Demand (optional mods)
	bool OnDemandBreakup(RE::Actor* a, Rel& r);   // (1.2) broke up in OStim On Demand -> break up here too; true if so
	bool AmorousImport(RE::Actor* a, Rel& r);   // (1.1) Amorous Adventures lover -> Heartbound partner, once; true if taken over
	// (1.1) friendship (Friend.cpp)
	bool OrientationFits(RE::Actor* a);          // settings + {his} orientation, without the friendship / partner rules
	const char* FriendLevelName(int level);
	int BestFriendCount();
	int FriendEval(RE::Actor* a, const Rel& r, const std::string& act, std::string& why);   // chance for fr_* (why = reason it can't be done)
	int FriendApply(RE::Actor* a, Rel& r, const std::string& act, bool ok);              // effects of fr_*
	void FriendCare(RE::Actor* a, Rel& r, const std::string& act, int result);           // time together lets it grow
	void FriendDaily(RE::Actor* a, Rel& r, double absent);
	bool FriendMoreAnswer(RE::Actor* a, Rel& r);                                          // {he} comes back to "more than a friend"
	std::string FriendAdvice(RE::Actor* friendActor, bool dry);                          // an honest word about your love life
	int FriendRank(const Rel& r);                                                          // Skyrim relationship rank for a friend
	float Likeability(RE::Actor* a);                                                       // how much {he} likes you as a person (not romantically), 0..100
	bool FriendlyOnly(RE::Actor* a);                                                       // {he} can like you, but not romantically: blue hearts
	void FriendStart(RE::Actor* a, Rel& r);                                                // you agreed - friends from now on
	void FriendNpcOfferAnswer(RE::Actor* a, Rel& r, const std::string& ans);              // {he} asked "friends?"
	float Attraction(RE::Actor* a);          // 0..100, how much this NPC is drawn to the player
	float Charm(std::vector<std::pair<std::string, int>>* parts = nullptr);
	// how fearsome you look, Fable-style (Presence.cpp)
	float Menace(std::vector<std::pair<std::string, int>>* parts = nullptr, RE::Actor* viewer = nullptr);
	// (1.2.5) reveal: how much skin it shows, 0..10 - draws some people in and puts others off (RevealEffect)
	struct ItemLook { int attr = 0; int fear = 0; std::string why; int reveal = 0; };
	ItemLook AutoLook(RE::TESObjectARMO* o);
	ItemLook Look(RE::TESObjectARMO* o, bool* own = nullptr);
	void SetLook(RE::TESObjectARMO* o, int attr, int fear);
	void ResetLook(RE::TESObjectARMO* o);
	std::vector<RE::TESObjectARMO*> WornPieces();
	int OutfitAttraction();
	int Revealing();                              // (1.2.5) 0..10: how revealing your outfit is (nothing on the body: 10)
	float RevealTaste(RE::Actor* a);              // -1..1: what this person thinks of it
	float RevealEffect(RE::Actor* a, const Rel* r);
	void SetDropLook(RE::FormID id, const ItemLook& l);   // (1.2.5) Outfits/*.json
	std::string FitKey(RE::TESForm* f);
	int ArmorStyle(std::string* name = nullptr);
	bool InReach(RE::Actor* a, float maxDist);
	RE::FormID HairId();
	// life together (Life.cpp)
	int LifeAttempt(RE::Actor* a, Rel& r, const std::string& what);
	void LifeTick(RE::Actor* player);
	bool HasRealJob(RE::Actor* a);
	bool IsPlayerHome(RE::TESObjectCELL* c);
	RE::TESObjectREFR* FindHomeSpot(RE::TESObjectCELL* c, const char* kind, RE::NiPoint3 from, const std::vector<RE::FormID>* skip = nullptr);
	bool HomeNews(RE::Actor* a, Rel& r);   // greet you at home - true = said it
	struct Workplace
	{
		std::string name;
		std::uint32_t hash = 0;
		RE::FormID package = 0, replaces = 0;
		float from = 8.0f, to = 18.0f;
		std::vector<RE::FormID> factions;
	};
	void LoadWorkplaces();
	void AddWorkplace(Workplace w);
	const Workplace* FindWorkplace(std::uint32_t hash);
	const std::vector<Workplace>& Workplaces();
	bool WorkHours(const Workplace& w, float hour);
	bool AtWork(RE::Actor* a);
	extern std::atomic<bool> g_lifeResync;
	extern std::atomic<RE::FormID> g_lockedId;   // who stands in the conversation lock (still, facing you) right now
	extern std::atomic<RE::FormID> g_holdId;   // she was walked up to you and is held there until it is over
	extern std::chrono::steady_clock::time_point g_holdSince;   // set after loading: everyone's AI is checked at once
	void VoiceCensus();
	float StyleTaste(RE::Actor* a, int st);
	float StyleEffect(RE::Actor* a, const Rel* r);
	std::string StyleOpinion(RE::Actor* a);
	float MenaceTaste(int pers);
	float MenaceEffect(RE::Actor* a, const Rel* r);
	int HairStyle();
	bool HelmetOn();
	bool NoticeHair(RE::Actor* a, Rel& r);
	int AutoStage(const Rel& r, bool interested);
	void UpdateStage(RE::Actor* a, Rel& r, bool announce = true);
	void AwwwListen();   // (1.2.4) Awwww - Interactive Touch: its API arrives at kPostPostLoad
	void AwwwInit();     // (1.2.4) at kDataLoaded: Awww.esp there? then its touches count
	void AwwwSync();     // (1.2.4) per-second pass: Heartbound's people get their rank in Awww, the hurt say no
	void AwwwReset();
	void AwwwTestTouch(RE::Actor* a, const char* touch);   // (1.2.9) self-test: a touch as if Awww had sent it
	bool AwwwSceneActive();
	// (1.2.7) OSL Aroused, OStim Afterglow & Desires, Post-Scene Aftercare (Compat.cpp)
	void CompatInit();
	bool OslThere();
	float OslArousal(RE::Actor* a);                              // -1 without OSL Aroused
	void OslNudge(RE::Actor* a, float by, const char* why);      // Heartbound moments OSL cannot see
	float FeltDesire(RE::Actor* a, const Rel& r);                // desire, coloured by arousal
	int AgHearts(RE::Actor* a);                                  // Afterglow hearts 1..5, -1 none
	bool AgBusy(RE::Actor* a);                                   // Afterglow is about to talk to you through {him}
	bool AftercareBath();                                        // Aftercare's bath runs on the player
	std::string SkyrimNetJson(RE::Actor* a);
	RE::FormID ConsortId();                                      // (1.2.7) Realmforge: partner/spouse shown at court
	void RealmDeed(const std::string& deed);                     // (1.2.7) Realmforge: a deed of the ruler                     // (1.2.7) what SkyrimNet's AI is told about you two   // (1.2.4) an Awww pat scene is running right now
	void SyncDialogueConditions();   // (1.2.2) "About us..." conditions: setting -> HB_AboutUsMode, stage -> HB_StageFaction rank
	int ShownStage(const Rel& r);
	int DirtTier(RE::Actor* a);
	bool InInn();
	void OnPlayerHit(RE::FormID id);
	void RegisterHitSink();   // you strike someone who knows you: fear, a crossed-out heart, lasting damage
	float StressLevel();                        // Stress and Fear: 0..100, -1 = not installed
	void StressAdd(float delta, const char* why);
	void StressFor(float delta, const char* key, RE::Actor* a);   // (1.2.8) key translated, then {n} filled in
	int DrunkLevel(RE::Actor* a);        // 0 sober .. 3 (Heartbound's drunk ability)
	RE::SpellItem* VomitSprayFor(RE::Actor* a);   // the spray spell, only if Animated Inebriation's model and sound are installed
	void Drink(RE::Actor* a, RE::TESForm* drink);
	bool IsAlcoholDrink(RE::TESForm* f);
	void DrinkTick();
	void ResetDrinks();
	void RegisterDrinkSink();
	int DrunkNature(RE::Actor* a);       // 0 merry, 1 amorous, 2 maudlin, 3 mean, 4 can't hold drink
	const char* DrunkNatureName(int n);
	bool Bloody(RE::Actor* a);
	void Heartbreak(RE::Actor* a, Rel& r, bool byPlayer);
	void AddSpark(RE::Actor* a, Rel& r, float amount);   // attraction can grow - if the character is open to it   // rejection or breakup: reaction and recovery by personality   // what the player sees (a secret crush still looks like a friend)
	bool AcceptsOthers(RE::Actor* a, const Rel& r);
	int PartnerCount();
	const char* StageName(int stage, bool female);
	const char* PersName(int pers);
	int LeadsScene(RE::Actor* a);   // 1 they lead, 0 you lead, -1 OStim decides
	bool AutoLeads(RE::Actor* a, std::string* why = nullptr);   // (1.5) the partner drives this scene (OStim auto mode)
	bool TakesLead(RE::Actor* a);   // Commanding (or set to lead on their page)
	void LoadVoicePacks();                                    // SKSE/Plugins/Herzensband/Voices/*.json
	// (1.2.5) other mods bring their own people and places
	void LoadProfiles();                                      // SKSE/Plugins/Herzensband/Profiles/*.json
	const SpecialProfile* FindDropProfile(RE::FormID base);
	void LoadOutfits();                                       // (1.2.5) SKSE/Plugins/Herzensband/Outfits/*.json
	void LoadDateSpots();                                     // SKSE/Plugins/Herzensband/DateSpots/*.json
	RE::TESObjectREFR* DateSpotFor(RE::Actor* a);             // a date place another mod offers for {him}, or nullptr
	std::string DateSpotName(RE::TESObjectREFR* spot);
	const char* VoicePackByType(RE::FormID voiceType);        // a pack that lists this voice type
	const char* VoicePackFallback(bool female, int pers);     // a pack for this sex (and personality)
	struct VoiceChoice { const char* folder; std::string name; };
	std::vector<VoiceChoice> VoiceChoices(bool female);       // (1.3) every installed Heartbound voice for this sex, for the pick on a person's page
	std::uint32_t VoiceHash(const char* folder);
	const char* VoiceFolderOf(RE::Actor* a);                  // the voice Heartbound uses for {him} now (picked or automatic)
	const char* AutoVoiceFolder(RE::Actor* a);                // the automatic one, by {his} voice type
	const char* CatName(int cat);
	std::string MoodText(RE::Actor* a, const Rel& r);
	std::string MoodKey(const Rel& r);
	int Chance(RE::Actor* a, const std::string& action);   // -1 not available
	std::string Unavailable(RE::Actor* a, const std::string& action);   // reason text, empty when available
	int Attempt(RE::Actor* a, const std::string& action);  // 1 success, 0 failed, -1 not available
	void SceneEnded(RE::Actor* a, const std::string& kind);
	void FirstTime(RE::Actor* a, int bits, bool speakNow);
	// (1.2.5) Fertility Mode Reloaded: kind 1 conceived, 2 born, 3 lost (miscarriage, abortion, the baby died), 4 cancelled in its menu
	void FertilityEvent(RE::Actor* mother, RE::Actor* father, int kind);
	bool BabyWords(RE::Actor* a, Rel& r);   // {his} pending words about your child, face to face; true = said   // (1.2.4) OVirginity: bits 1 = {his} first, 2 = yours
	bool FirstTimeWords(RE::Actor* a);                         // says the pending first-time words instead of the usual ones
	int ReportIntimacy(RE::Actor* partner, int level);
	void GiftItem(RE::Actor* a, RE::TESForm* item, int count);
	void GiftDone(RE::Actor* a);
	void PromptAnswered(RE::Actor* a, const std::string& action, const std::string& answer);
	void DailyUpkeep();
	void ImportORomance(RE::Actor* a, float love, int partner, float like, float hate);
	void ArrangeMeeting(RE::Actor* a, bool affair, int forceType = -1);                   // NPC chooses type and time, asks Papyrus for a spot
	void SetMeetingSpot(RE::Actor* a, RE::TESObjectREFR* spot, const std::string& place, int type);
	void MeetingDone(RE::Actor* a, int result);                       // 1 met and accepted, 0 met and declined
	void MeetingTick();                                               // AI tick: prepare, arrive, stood up
	std::string MeetingGuide();                                       // HUD line while a meeting is due
	extern Rendezvous g_rdv;
	extern bool g_imported;
	int HotkeyCode(int idx);
	void SerializeAll(SKSE::SerializationInterface* s);
	void DeserializeAll(SKSE::SerializationInterface* s);
	void RevertAll();

	// Legende (optional): reputation in, relationship events out
	struct LegendeMod { float charm = 0, attraction = 0, initiative = 1, aff0 = 0, trust0 = 0, weight = 0, friendliness = 0; bool valid = false; };
	bool LegendeLoaded();
	LegendeMod GetLegendeMod(RE::Actor* a);
	void LegendeFirstMeeting(RE::Actor* a, Rel& r);
	void LegendeBaseline(RE::Actor* a, const Rel& r);
	void LegendeInfidelity(RE::Actor* betrayed, RE::Actor* other, bool seen);
	void LegendeTick();
	void LegendeReset();
	// (1.1) rumours about your love life, both ways: what you do goes to Legende, what people have heard comes back
	void LegendeAct(const char* act, float amount, RE::Actor* about);                     // partner_mistreated, heart_broken, devoted_partner, friend_betrayed
	void LegendeHearStories(RE::Actor* a, Rel& r, double minDays, bool quiet);            // stories this person knows - each one counts once
	void LegendeSaveStories(SKSE::SerializationInterface* s);
	void LegendeLoadStories(SKSE::SerializationInterface* s);
	void AddJealousy(RE::Actor* partner, float amount);

	// ------------------------------------------------------------------ outputs
	void Toast(const std::string& text, int kind = 0);   // 0 info, 1 love, 2 hurt, 3 jealous, 4 stage, 5 quote
	void Narrate(const std::string& raw, RE::Actor* a, int kind);
	float Speak(RE::Actor* a, const std::string& text);   // seconds the line lasts (0 = no recording)
	bool Speaking(RE::Actor* a);   // (1.4) a Heartbound line of {his} is still playing
	bool HasRecording(RE::Actor* a, const std::string& text);   // (1.4) Heartbound has this line in {his} voice
	// (1.4) one of Skyrim's own lines, played from the player's own voice archive (Sound\Voice\Skyrim.esm\<folder>\<file>)
	float SpeakGame(RE::Actor* a, const char* folder, const char* file, float secs, const char* mouth, const char* ext = ".wav");
	bool VoicePlaying(RE::Actor* a);   // (1.4 test) {his} line really sounds right now
	void StopSpeech(RE::Actor* a);                         // she breaks off: her line and her lips stop
	void Quote(RE::Actor* a, const std::string& text, int kind = 5);
	void Say(RE::Actor* a, const std::string& key);
	std::string GameStr(const char* s);
	void Face(RE::Actor* a, const char* mood, float seconds = 4.0f);
	void SendEvent(const char* name, const std::string& str, float num, RE::TESForm* sender);
	std::string Pick(const std::vector<const char*>& pool);
	std::string Fill(std::string text, RE::Actor* a);   // {n} name, {he}/{He}/{him}/{his}/{His}/{himself} pronouns (female: she/She/her/her/Her/herself)

	// ------------------------------------------------------------------ (1.2) translations (Lang.cpp)
	void LangLoad();                                     // Translations\<LANGUAGE>.json, once the game's data is loaded
	void LangRecheck();                                  // (1.2.5) after the first save has loaded: guess the language again
	bool LangActive();
	std::string LangName();
	void LangFramework(const char* language);            // (1.2.7) translation framework: language in effect for Heartbound
	void LangConnectFramework(void (*cb)(const char*, const char*, void*));   // (1.2.7) kPostLoad; no framework: old behaviour
	std::string Tr(const std::string& english);          // the translation, or the English text itself
	std::string Tf(const char* english, std::initializer_list<std::string> args);   // translated, {0} {1} ... filled in
	std::string TrGender(std::string s, bool female);    // {male|female} -> one of the two
	std::string TrJson(const std::string& json);         // every text value of a page / prompt translated
	std::string LangPageWords();                         // the words menu.html draws itself, as a JS object
	std::vector<std::string> LangLeftovers(const std::string& json);   // test: text values of a page that are not translated
	float Rand01();

	// ------------------------------------------------------------------ UI (UI.cpp)
	namespace UI
	{
		void Init();
		void ShowHudEarly();   // (1.2.7) a save loaded: the subtitle layer is shown before anyone speaks
		bool Ready();
		std::string CamTest(RE::Actor* a, int step);   // (1.4) self-test: zoom after the dialogue camera
		std::string FocusTest(int step);   // (1.4) self-test: another view takes the focus
		void OpenMain();
		void OpenPerson(RE::Actor* a);
		void OpenTalk(RE::Actor* a);
		bool TalkingTo(RE::FormID id);   // our quick dialogue is open on her
		void EmoteSym(RE::Actor* a, const char* sym);   // heart, hearts, broken, cloud, question, disgust, fear   // quick dialogue (hold Activate)
		void CloseMenu();
		bool MenuOpen();
		// (1.1) Skyrim's dialogue opened / closed: right after the quick dialogue opened it is the release of the same
		// Activate press slipping through (another mod got around the block) - Heartbound closes it and keeps its own
		bool SkyrimDialogueOpened(RE::Actor* a);
		void SkyrimDialogueClosed();
		void GameMenuClosed();   // (1.2.6) a dialogue camera that waited for a menu goes back
		bool PromptOpen();
		bool Ask(RE::Actor* a, const std::string& action);   // false: no prompt needed (auto)
		void Emote(RE::Actor* a, const char* mood);
		void FrameScene(RE::Actor* npc);
		float FreeRoom(RE::Actor* npc);   // smallest free distance around the two of you (12 directions, knee and hip height), max 200
		void EndSceneCamera();
		extern bool testPadLocks;   // (1.4) self-test: lock as with a controller (menus, fighting too)
		void BlockActivate(bool block);   // (1.3.1) for the self-test
		void MenuControls(bool opened);   // (1.4) the same for Skyrim's dialogue opening right after our menu
		void SceneControls(bool started);   // (1.2.6) what our menu still held when a scene began comes back after it
		void LangChanged();   // (1.2.7) language switched while playing: redraw an open menu
		void CloseForInterruption(const char* why);   // (1.2.2) Skyrim dialogue / scene took over: our menu or question closes
		void DebugCommand(const std::string& c);   // free camera: a clear view of the couple from the most open side of the room
		void ShowToast(const std::string& text, int kind);
		void PadInput(const char* act);
		void OnHotkey();
		void Refresh();
		void SetGuide(const std::string& text);
		std::string DebugPage(const std::string& page, RE::FormID person);
		std::string ViewState();
		void ProcessInput(RE::InputEvent* const* ev);
		extern std::atomic<bool> inScene;
	}
	int Gesture(const std::string& kind);
	void StartSelfTest(int withScene);   // console: cgf "HB_Core.SelfTest" 0  -> results in Herzensband.log (lines "TEST")

	// ------------------------------------------------------------------ AI (AI.cpp)
	namespace AI
	{
		void Start();
		void ForgetRank(RE::Actor* a);   // (1.3.1) "forget everything": Skyrim's rank down from lover, so OStim On Demand lets go too
		void SetInGame();   // (1.2.2) first save / new game loaded: the per-second pass may run
		void Tick();   // main thread
		extern std::atomic<bool> busy;
		extern std::atomic<double> busySince;
		void SetBusy(bool b);
		void TogetherAndDanger(double now);
		bool OverlayOpen();   // (1.2) an overlay window (OAR editor, ImGui menus) has the mouse
		std::string OverlayReport();
		std::string QuietReport(RE::Actor* a);   // (1.2) test
		std::vector<RE::Actor*> BedPartners();
		std::vector<RE::Actor*> NearbyActors(float radius);
		bool SkyrimNetAction(RE::Actor* a, const std::string& act, bool fire);   // (1.2.7)
		bool ActorFreePub(RE::Actor* a, bool seatedOk = false);   // (1.4) free to talk: not fighting, in a scene or a conversation (sitting only if seatedOk)
		void BanterWatch();                // (1.4) Banter.cpp: every second - who fought at your side
		bool BanterTick(double realNow);   // (1.4) a remark to you, or two partners talking (true: something was said)
		std::string BanterTest(int what);  // (1.4) test: 0 a remark now, 1 an exchange now
		bool BanterQueued();
		std::string BanterGameTest(RE::Actor* a, const char* ext);   // (1.4 test) plays one of Skyrim's own lines
		size_t BanterGameLines();
	}
}
