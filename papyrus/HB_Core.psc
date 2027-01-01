Scriptname HB_Core Hidden
{Herzensband - natives of HerzensbandCore.dll}

bool Function IsReady() Global Native
int Function GetVersion() Global Native
int Function Attempt(Actor akActor, string asAction) Global Native
Function SceneEnded(Actor akActor, string asKind) Global Native
int Function ReportIntimacy(Actor akPartner, int aiLevel) Global Native
Function FirstTime(Actor akPartner, int aiBits, bool abSpeakNow) Global Native   ; (1.2.4) OVirginity Reflowered
Function Fertility(Actor akMother, Actor akFather, int aiKind) Global Native   ; (1.2.5) Fertility Mode Reloaded: 1 conceived, 2 born, 3 lost, 4 cancelled
; for other mods (Legende): a partner of yours saw you betray her - SexLab, or anything Heartbound does not watch itself
Function AddJealousy(Actor akPartner, float afAmount) Global Native
Function GiftItem(Actor akActor, Form akItem, int aiCount) Global Native
Function GiftDone(Actor akActor) Global Native
bool Function TalkingTo(Actor akActor) Global Native
Function DialogueLock(Actor akActor, bool abOn) Global Native
bool Function Ask(Actor akActor, string asAction) Global Native
Function SetBusy(bool abBusy) Global Native
Function Toast(string asText, int aiKind = 0) Global Native
Function Quote(Actor akActor, string asText, int aiKind = 5) Global Native
int Function GetStage(Actor akActor) Global Native
bool Function KeepsFaithful(Actor akActor) Global Native   ; (1.2.7) partner who does not share the player
float Function GetStat(Actor akActor, string asKey) Global Native
int Function GetSetting(string asKey) Global Native
Function SetSetting(string asKey, int aiValue) Global Native
Actor[] Function GetBedPartners() Global Native
Function ImportORomance(Actor akActor, float afLove, int aiPartner, float afLike, float afHate) Global Native
bool Function NeedsImport() Global Native
Function MarkImported() Global Native
Function SetMeetingSpot(Actor akActor, ObjectReference akSpot, string asPlace, int aiType) Global Native
ObjectReference Function DateSpot(Actor akActor) Global Native   ; (1.2.5) a date place from DateSpots\*.json for this person, or None
string Function DateSpotName(ObjectReference akSpot) Global Native
Function MeetingDone(Actor akActor, int aiResult) Global Native
Actor Function GetMeetingActor() Global Native
ObjectReference Function GetMeetingSpot() Global Native
int Function GetMeetingState() Global Native
int Function GetMeetingType() Global Native
float Function GetMeetingHoursLeft() Global Native
int Function Gesture(string asKind) Global Native
Function SetInScene(bool abInScene) Global Native
float Function Attraction(Actor akActor) Global Native
bool Function Interested(Actor akActor) Global Native
Function OpenMenu() Global Native
ObjectReference Function FindHomeDoor(Actor akActor) Global Native
Function OpenHome(Actor akActor, bool abOpen) Global Native
bool Function IsAtHome(Actor akActor) Global Native
Function Say(Actor akActor, string asKey) Global Native
Function Note(Actor akActor, string asKey) Global Native
Function SelfTest(int aiWithScene = 0) Global Native
Function TestReport(string asText) Global Native
Function DebugSet(Actor akActor, float afAff, float afDesire, int aiStage = -1) Global Native
Function DebugInitiative(Actor akActor, string asAction) Global Native
Function DebugFriend(Actor akActor, float afBond) Global Native   ; test: friendship value (1.1)
Function OpenPerson(Actor akActor) Global Native
Actor Function GetConsort() Global Native                     ; (1.2.7) Realmforge: partner/spouse at court, None = nobody
Function RealmDeed(string asDeed) Global Native               ; (1.2.7) Realmforge: a deed of the ruler
string Function SkyrimNetJson(Actor akActor) Global Native                 ; (1.2.7) SkyrimNet decorator data
bool Function SkyrimNetCan(Actor akActor, string asAction) Global Native   ; (1.2.7) may SkyrimNet's AI choose this?
bool Function SkyrimNetDo(Actor akActor, string asAction) Global Native    ; (1.2.7) ... then through Heartbound
bool Function OpenSleepMenu() Global Native    ; (1.4) Skyrim's own sleep menu (real sleep: level up, Rested, survival mods)
Function OpenTalk(Actor akActor) Global Native
Function HoldStarted(Actor akActor) Global Native
Function HoldEnded(Actor akActor) Global Native
Function DebugPad(string asKey) Global Native
Function CloseMenus() Global Native
bool Function IsPromptOpen() Global Native
Function DebugAction(Actor akActor, string asAction) Global Native
; free camera: frame the couple from the most open side of the room
Function FrameScene(Actor akNpc) Global Native
; (1.2.5) true when another mod films the scenes (OSpotlight): Heartbound leaves the scene camera alone
bool Function SceneCameraByOther() Global Native
Function DebugBond(Actor akNpc, string asCmd) Global Native
Function EndSceneCamera() Global Native
; the player's ticked scene for a category ("" = automatic); with furniture: "id|bed"
string Function UserScene(string asCategory) Global Native
Function DebugMenu(string asCommand) Global Native
Function DebugEmote(Actor akActor, string asSymbol) Global Native
Function MeetingNotYet() Global Native
Function TalkNow(Actor akActor) Global Native
; life together: [state, slot, bed form id, kitchen form id, keeps job, setup]
int[] Function LifeInfo(Actor akActor) Global Native
; workplaces - other mods can offer your partner a job: from..to hours their package runs, then she comes home
Package Function WorkPackage(Actor akActor) Global Native
; (1.1) "Prepare to uninstall": switches Heartbound off in this save (saved), and back on
Function SetOff(bool abOff) Global Native
bool Function IsOff() Global Native
Actor[] Function KnownActors() Global Native
Function DebugLangScan(Actor akNear) Global Native   ; (1.2) test: untranslated texts on the menu pages -> log
Function DebugQuiet(Actor akActor) Global Native   ; (1.2) test: would Heartbound start something now? -> log
string Function Tr(string asEnglish) Global Native   ; (1.2) the text in the player's language (Translations\<LANGUAGE>.json)
ObjectReference Function LifeSpot(Actor akActor, int aiWhich) Global Native
ObjectReference Function LifeNextBed(Actor akActor) Global Native
bool Function SnapToNavmesh(Actor akActor) Global Native
Spell Function VomitSpray(Actor akActor) Global Native   ; None unless Animated Inebriation's spray model and sound are installed
Actor Function WorkReplaces(Actor akActor) Global Native
bool Function AtWork(Actor akActor) Global Native
Function RegisterWorkplace(string asName, Package akPackage, float afFrom, float afTo, Actor akReplaces) Global Native

; test helper: put on a piece the way any mod script does it - into the pack, then a normal EquipItem
bool Function TestWear(int aiFormId) Global
	Armor arm = Game.GetFormEx(aiFormId) as Armor
	Actor p = Game.GetPlayer()
	if !arm || !p
		return false
	endif
	if p.GetItemCount(arm) == 0
		p.AddItem(arm, 1, true)
	endif
	Utility.Wait(0.5)
	p.EquipItem(arm, false, true)
	Utility.Wait(1.0)
	return p.IsEquipped(arm)
EndFunction

; ---- test helpers (removed for publishing)
int Function TestCount(Actor akActor, int aiFormId) Global
	Form f = Game.GetForm(aiFormId)
	if !akActor || !f
		return -1
	endif
	return akActor.GetItemCount(f)
EndFunction

; the gift of a drink, as the gift menu does it: from your pack into hers, then the menu closes
Function TestGiveDrink(Actor akActor, int aiFormId) Global
	Actor p = Game.GetPlayer()
	Form f = Game.GetForm(aiFormId)
	if !akActor || !f
		return
	endif
	if p.GetItemCount(f) < 1
		p.AddItem(f, 1, true)
	endif
	p.RemoveItem(f, 1, true, akActor)
	HB_Core.GiftItem(akActor, f, 1)
	HB_Core.GiftDone(akActor)
EndFunction

; 0 sober .. 3 blind drunk (Heartbound's drunk ability)
int Function TestDrunk(Actor akActor) Global
	int i = 3
	while i >= 1
		Spell sp = Game.GetFormFromFile(0x956 + i, "Herzensband.esp") as Spell
		if sp && akActor.HasSpell(sp)
			return i
		endif
		i -= 1
	endwhile
	return 0
EndFunction

; you drink from your own pack, as in the inventory (the item is used up, the equip event fires)
ObjectReference Function TestDoorInto(string asCellName) Global Native

; test: is the MCM page there (quest running, registered under its name)?
string Function TestMcm() Global
	Quest q = Game.GetFormFromFile(0x960, "Herzensband.esp") as Quest
	if !q
		return "no quest"
	endif
	HB_MCM m = q as HB_MCM
	return "running " + q.IsRunning() + ", page '" + m.ModName + "', key " + m.KeyNow() + ", pad " + m.PadNow()
EndFunction

; test: you travel to a place the way a player does (fast travel - followers come along) and walk in through the door
bool Function TestTravelInto(string asCellName) Global
	ObjectReference entry = TestDoorInto(asCellName)
	if !entry
		return false
	endif
	Game.FastTravel(entry)
	return true
EndFunction

; test: you open the door and walk in (your companions come along through the door, as always in Skyrim)
bool Function TestEnter(string asCellName) Global
	ObjectReference entry = TestDoorInto(asCellName)
	if !entry
		return false
	endif
	entry.Lock(false)   ; the test save may not own the house: only for this unsaved test run
	entry.Activate(Game.GetPlayer())
	return true
EndFunction

Function TestPlayerDrink(int aiFormId) Global
	Actor p = Game.GetPlayer()
	Potion f = Game.GetForm(aiFormId) as Potion
	if f
		p.AddItem(f, 1, true)
		p.EquipItem(f, false, true)
	endif
EndFunction

float Function TestStress() Global
	GlobalVariable g = Game.GetFormFromFile(0x801, "Stress and Fear.esp") as GlobalVariable
	if g
		return g.GetValue()
	endif
	return -1.0
EndFunction

Function TestStressSet(float afValue) Global
	GlobalVariable g = Game.GetFormFromFile(0x801, "Stress and Fear.esp") as GlobalVariable
	if g
		g.SetValue(afValue)
	endif
EndFunction
