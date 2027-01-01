Scriptname HB_Main extends Quest
{Herzensband - executes what the DLL decides: OStim scenes, approaching, faces, gifts, meetings, bed and sleep}

; alias 0 Player (HB_PlayerAlias), alias 1 GiftTarget (HB_GiftAlias)
; Herzensband.esp: 0x800 HB_MainQuest, 0x801 HB_MeetQuest (alias 0 Date, alias 1 Spot; objective 10 spot, 20 home)

string Property GropeActions = "gropingbreast,gropingbutt,gropingthigh,rubbingclitoris,vaginalfingering,analfingering,grindingpenis,grindingobject,mounting,holdingpenis,stroking" AutoReadOnly
string Property SexActions = "vaginalsex,analsex,blowjob,cunnilingus,handjob,fingering,tribbing,boobjob,footjob,rubbingpenisagainstface,deepthroat,anilingus,thighjob,grindingthigh,grindingobject,lickingnipples,lickingpenis,lickingtesticles,suckingnipples,rimjob,femalemasturbation,malemasturbation" AutoReadOnly

Actor player
Quest meetQ
ReferenceAlias giftAlias
int ourThread = -1
string ourKind = ""
string tenderScene = ""   ; (1.2.7) a hug/kiss stays this scene - OStim's scene menu may not lead on
int watchThread = -1

Event OnUpdate()
	if HB_Core.IsOff()   ; (1.1) prepared for removal
		return
	endif
	if watchThread >= 0 && watchThread == ourThread && OThread.IsRunning(watchThread)
		HB_Core.TestReport("scene watchdog: ending thread " + watchThread)
		OThread.Stop(watchThread)
	endif
	watchThread = -1
EndEvent
float[] ostimSaved
bool ostimQuiet = false

; OStim.esp globals: 0xE45 add actors at start, 0xDEF/0xDF0 player always dom/sub (straight), 0xDF1/0xDF2 (same sex), 0xDF3-0xDF5 'player selects role' (off)
Function QuietOStim(Actor npc)
	int[] ids = OStimGlobalIds()
	if !ostimQuiet
		ostimSaved = new float[8]
		int i = 0
		while i < 8
			GlobalVariable g = Game.GetFormFromFile(ids[i], "OStim.esp") as GlobalVariable
			if g
				ostimSaved[i] = g.GetValue()
			else
				ostimSaved[i] = -1.0
			endif
			i += 1
		endwhile
		ostimQuiet = true
	endif
	; (1.1) only OStim's two questions are kept quiet during our own scene: "who else joins?" (0) and "dom or sub?" (5-7).
	; The player's roles (always dom / always sub, 1-4) are never touched any more: forced on, OStim found no starting
	; animation for many couples - and if a save was loaded mid-scene they stayed on and broke every other OStim scene too
	; (NPCs Approach, OStim's own key). Who leads is set for our scene alone (OThreadBuilder.SetDominantActors).
	int j = 0
	while j < 8
		if j == 0 || j >= 5
			GlobalVariable g2 = Game.GetFormFromFile(ids[j], "OStim.esp") as GlobalVariable
			if g2
				g2.SetValue(0.0)
			endif
		endif
		j += 1
	endwhile
	HB_Core.TestReport("ostim quiet (questions only)")
EndFunction

Function RestoreOStim()
	RestoreFreeCam()   ; (1.4) everywhere OStim's settings go back (scene end, failed start, load, uninstall)
	if !ostimQuiet
		return
	endif
	int[] ids = OStimGlobalIds()
	int i = 0
	while i < 8
		GlobalVariable g = Game.GetFormFromFile(ids[i], "OStim.esp") as GlobalVariable
		if g && ostimSaved[i] >= 0.0
			g.SetValue(ostimSaved[i])
		endif
		i += 1
	endwhile
	ostimQuiet = false
EndFunction

int[] Function OStimGlobalIds()
	int[] ids = new int[8]
	ids[5] = 0xDF3   ; player selects role: straight
	ids[6] = 0xDF4   ; same sex
	ids[7] = 0xDF5   ; threesome
	ids[0] = 0xE45
	ids[1] = 0xDEF
	ids[2] = 0xDF0
	ids[3] = 0xDF1
	ids[4] = 0xDF2
	return ids
EndFunction
Actor ourPartner
ObjectReference ourFurn
bool sleptInBed   ; (1.2.5) set in OnSleepStart
Actor sleepWith   ; (1.4) asleep together through Skyrim's sleep menu: the night is with {him}
float lastSleepStart = -1.0   ; (1.4) game time of the last sleep
float lastSleepEnd = -1.0     ; (1.4) and when you woke up
bool povMode = false
bool meetSex = false

; ------------------------------------------------------------------ setup
Event OnInit()
	Init()
EndEvent

Function Init()
	player = Game.GetPlayer()
	meetQ = Game.GetFormFromFile(0x801, "Herzensband.esp") as Quest
	giftAlias = GetAliasById(1) as ReferenceAlias
	RegisterForModEvent("HB_Action", "OnHBAction")
	RegisterForModEvent("HB_Initiative", "OnHBInit")
	RegisterForModEvent("HB_Prompt", "OnHBPrompt")
	RegisterForModEvent("HB_Face", "OnHBFace")
	RegisterForModEvent("HB_Notify", "OnHBNotify")
	RegisterForModEvent("HB_Test", "OnHBTest")
	RegisterForModEvent("HB_Walk", "OnHBWalk")
	RegisterForModEvent("HB_Milestone", "OnHBMilestone")   ; (1.2.7) OStim Afterglow: Heartbound milestones count there
	RegisterForModEvent("Realmforge_Deed", "OnRealmDeed")   ; (1.2.7) Realmforge (our own mod): deeds of the ruler
	RegisterForModEvent("ostim_thread_start", "OnOStimStart")
	RegisterForModEvent("ostim_thread_end", "OnOStimEnd")
	RegisterForModEvent("ostim_thread_scenechanged", "OnOStimSceneChanged")   ; (1.2.7)
	RegisterForModEvent("HB_VirginLate", "OnVirginLate")   ; (1.2.4) OVirginity: late first-time check
	; (1.2.5) Fertility Mode Reloaded: Heartbound only listens - a child with someone you love
	RegisterForModEvent("FMR_Conception", "OnFMRConception")
	RegisterForModEvent("FMR_BabyBirth", "OnFMRBirth")
	RegisterForModEvent("FMR_Abort", "OnFMRAbort")
	RegisterForModEvent("FMR_PregnancyCancelled", "OnFMRCancelled")
	RegisterForModEvent("FMR_BabyMiscarriage", "OnFMRMiscarriage")
	RegisterForModEvent("FMR_BabyDeath", "OnFMRBabyDeath")
	; (1.2.8) Being Female NG (BeeingFemale.esm): the same, through its own events - Heartbound only listens
	RegisterForModEvent("BeeingFemaleConception", "OnBFConception")
	RegisterForModEvent("BeeingFemaleBirth", "OnBFBirth")
	RegisterForModEvent("BeeingFemaleStillbirth", "OnBFStillbirth")
	RegisterForModEvent("BeeingFemaleAbort", "OnBFAbort")
	RegisterForSleep()
	; (1.2.7) SkyrimNet: its decorators are registered again on every load
	if Game.GetModByName("SkyrimNet.esp") != 255 && HB_Core.GetSetting("skyrimnet") != 0
		HB_SkyrimNet.Register()
	endif
	; a save made during one of our scenes kept OStim's settings changed (1.0 also forced the player's role): put the
	; player's own OStim settings back the moment the game loads - this also repairs saves already affected
	if (ostimQuiet || freeCamSaved >= 0.0) && !OActor.IsInOStim(player)
		RestoreOStim()
		HB_Core.TestReport("ostim settings restored after load")
	endif
	ourThread = -1
	HB_Core.SetBusy(false)
	HB_Core.SetInScene(false)
	if HB_Core.NeedsImport()
		ImportORomance(false)
	endif
	RefreshMeetQuest()
	Debug.Trace("[Herzensband] init, DLL version " + HB_Core.GetVersion())
EndFunction

; ------------------------------------------------------------------ menu actions
Event OnHBAction(string asEvent, string asAction, float afNum, Form akSender)
	Actor npc = akSender as Actor
	if asAction == "camera"
		ToggleCamera()
		return
	elseif asAction == "import"
		ImportORomance(true)
		return
	elseif asAction == "uninstall"
		Uninstall()
		return
	elseif asAction == "reenable"
		HB_Core.SetOff(false)
		Debug.MessageBox(HB_Core.Tr("Heartbound is switched on again."))
		return
	elseif StringUtil.Find(asAction, "gesture_") == 0
		DoGesture(StringUtil.Substring(asAction, 8))
		return
	endif
	if !npc
		return
	endif
	HB_Core.SetBusy(true)
	npc.SetLookAt(player)
	if asAction == "gift"
		DoGift(npc)
	elseif asAction == "hug" || asAction == "kiss"
		if HB_Core.Attempt(npc, asAction) == 1
			StartScene(npc, asAction, None)
			return
		endif
	elseif asAction == "intimate"
		if HB_Core.Attempt(npc, asAction) == 1
			StartScene(npc, "sex", None)
			return
		endif
	elseif asAction == "dance" || asAction == "embrace" || asAction == "hands" || asAction == "carry"
		if HB_Core.Attempt(npc, asAction) == 1
			StartScene(npc, asAction, None)
			return
		endif
	elseif asAction == "dinner"
		if HB_Core.Attempt(npc, "dinner") == 1
			DinnerDate(npc)
		endif
	elseif asAction == "bed"
		if HB_Core.Attempt(npc, "bed") == 1
			ObjectReference bed = FindBed(player, 4000.0)
			if bed
				StartScene(npc, "cuddle", bed)
				return
			endif
			HB_Core.Say(npc, "nobed")
		endif
	elseif StringUtil.Find(asAction, "life_") == 0
		if HB_Core.Attempt(npc, asAction) == 1
			LifeApply(npc, asAction)
		endif
	elseif asAction == "marry_temple"
		HB_Core.Attempt(npc, asAction)
		Faction pm = Game.GetForm(0x19809) as Faction
		if pm && !npc.IsInFaction(pm)
			npc.AddToFaction(pm)
		endif
	else
		HB_Core.Attempt(npc, asAction)
		if asAction == "talk" || asAction == "compliment" || asAction == "flirt"
			Utility.Wait(2.5)
		endif
	endif
	npc.ClearLookAt()
	HB_Core.SetBusy(false)
EndEvent

; ------------------------------------------------------------------ NPC initiative
Event OnHBInit(string asEvent, string asAction, float afNum, Form akSender)
	if HB_Core.IsOff()   ; (1.1) prepared for removal
		return
	endif
	Actor npc = akSender as Actor
	if asAction == "hold_clear"   ; after loading: nobody stays held from an old save
		Quest cq = Game.GetFormFromFile(0x81A, "Herzensband.esp") as Quest
		if cq
			ReferenceAlias ca = cq.GetAliasById(0) as ReferenceAlias
			Actor was = ca.GetActorReference()
			if was
				ca.Clear()
				was.SetDontMove(false)
				was.EvaluatePackage()
			endif
		endif
		if holdNpc
			Package come = Game.GetFormFromFile(0x81B, "Herzensband.esp") as Package
			ActorUtil.RemovePackageOverride(holdNpc, come)
			holdNpc.SetDontMove(false)
			holdNpc.EvaluatePackage()
		endif
		holdNpc = None
		return
	endif
	; nobody asks for something new while one of you is still in a scene (a dance, a kiss …)
	if npc && asAction != "glance" && asAction != "meet_release" && (OActor.IsInOStim(player) || OActor.IsInOStim(npc))
		HB_Core.TestReport("initiative " + asAction + " skipped - a scene is running")
		HB_Core.SetBusy(false)
		return
	endif
	if asAction == "glance"
		if npc && npc.Is3DLoaded()
			npc.SetLookAt(player)
			Utility.Wait(4.0)
			npc.ClearLookAt()
		endif
		return
	elseif asAction == "touch"
		; a secret crush comes close for a moment
		if npc && npc.Is3DLoaded() && !OActor.IsInOStim(npc)
			npc.SetLookAt(player)
			if npc.GetDistance(player) > 160.0 && npc.GetDistance(player) < 1500.0
				npc.PathToReference(player, 0.4)
			endif
			Utility.Wait(4.0)
			npc.ClearLookAt()
		endif
		return
	elseif asAction == "talk_hold"
		; you talk to her (quick dialogue): Heartbound takes her over - she stops, turns to you and waits,
		; like in a Skyrim conversation, and stays until whatever you choose is completely over
		if npc && !OActor.IsInOStim(npc)
			; locked like in a Skyrim conversation: she stops dead, faces you, no walking, no wandering off
			locking = true
			Lock(npc, true)
			if npc.GetSitState() == 0
				Debug.SendAnimationEvent(npc, "IdleForceDefaultState")   ; out of her walk cycle (never out of her chair)
			endif
			HoldInPlace(npc)
			locking = false
		endif
		return
	elseif asAction == "prompt_lock"    ; she asks you something: she stands still before you while you answer
		if npc && !OActor.IsInOStim(npc)
			Package come = Game.GetFormFromFile(0x81B, "Herzensband.esp") as Package
			ActorUtil.RemovePackageOverride(npc, come)   ; she is here: from walking to standing still
			Lock(npc, true)
		endif
		return
	elseif asAction == "look_at"
		; she speaks to you: she looks you in the eyes while she does - then her eyes are her own again
		; (unless Heartbound holds her or you are talking with her: then she keeps looking at you)
		if npc && !OActor.IsInOStim(npc)
			npc.SetLookAt(player)
			Utility.Wait(afNum)
			if npc != holdNpc && !HB_Core.TalkingTo(npc) && !OActor.IsInOStim(npc)
				npc.ClearLookAt()
			endif
		endif
		return
	elseif asAction == "talk_release"   ; menu closed without choosing anything
		ReleaseHold(npc, "menu closed")
		return
	elseif asAction == "hold_done"      ; Heartbound is finished with her (busy over, no scene, no question open)
		ReleaseHold(npc, "finished")
		return
	elseif asAction == "lock_clear"     ; the talk is over but she still stood locked: let her go
		if npc && npc != holdNpc && !OActor.IsInOStim(npc)
			Lock(npc, false)
			npc.ClearLookAt()
			HB_Core.TestReport("lock cleared: " + npc.GetDisplayName())
		endif
		return
	elseif asAction == "hold_release"   ; emergency brake
		if !OActor.IsInOStim(npc)
			ReleaseHold(npc, "watchdog")
		endif
		return
	elseif asAction == "life_sync"
		LifeSync(npc)
		return
	elseif asAction == "catch_up"
		if npc && !OActor.IsInOStim(npc) && !npc.IsInCombat()
			npc.MoveTo(player, -110.0 * Math.Sin(player.GetAngleZ()), -110.0 * Math.Cos(player.GetAngleZ()), 0.0, false)
			HB_Core.SnapToNavmesh(npc)   ; behind you may be a wall or a table
			npc.EvaluatePackage()
			HB_Core.TestReport("life: " + npc.GetDisplayName() + " caught up, distance " + npc.GetDistance(player))
		endif
		return
	elseif asAction == "vomit_start"
		; as Animated Inebriation does it: out of whatever idle into the base idle, which OAR swaps for throwing up; she stays put
		if npc && !OActor.IsInOStim(npc) && npc.GetSitState() == 0 && !npc.IsSwimming()
			if npc == player
				Game.ForceThirdPerson()   ; controls stay free until the spray is out: with any of them off the player casts nothing (measured 17.12.)
			else
				npc.SetHeadTracking(false)
				npc.KeepOffsetFromActor(npc, 0.0, 0.0, 0.0, afFollowRadius = 0.0)
			endif
			Debug.SendAnimationEvent(npc, "IdleForceDefaultState")
			MfgConsoleFunc.SetPhonemeModifier(npc, 0, 0, 100)
			npc.SetExpressionOverride(3, 100)
			HB_Core.TestReport("vomit: " + npc.GetDisplayName() + " starts (base idle, held), spray " + (HB_Core.VomitSpray(npc) != None))
			; the spray comes from the DLL 2 s later (Papyrus waits are unreliable while the player's scripts are busy)
		endif
		return
	elseif asAction == "vomit_hold"
		; the spray is out: now fighting goes off too, like the original after its cast
		if npc == player && npc.HasMagicEffectWithKeyword(Game.GetFormFromFile(0x95A, "Herzensband.esp") as Keyword)
			Game.DisablePlayerControls(true, true, true, false, true, false, true, true, 0)
		endif
		return
	elseif asAction == "vomit_end"
		if npc
			if npc == player
				Game.EnablePlayerControls()
			else
				npc.ClearKeepOffsetFromActor()
				npc.SetHeadTracking(true)
			endif
			MfgConsoleFunc.SetPhonemeModifier(npc, 0, 0, 0)
			npc.ClearExpressionOverride()
			if npc.GetSitState() == 0 && !npc.IsSwimming()
				Debug.SendAnimationEvent(npc, "idlewipebrow")
			endif
			HB_Core.TestReport("vomit: " + npc.GetDisplayName() + " done, wipes her mouth")
		endif
		return
	elseif asAction == "home_bed_in"
		; bedtime, she stands at the bed: she lies down (activating the bed is how NPCs get into furniture)
		if npc && !OActor.IsInOStim(npc) && !npc.IsInCombat() && npc != holdNpc
			ObjectReference bed = HB_Core.LifeSpot(npc, 1)
			if bed
				Faction hh = Game.GetForm(0x000F2073) as Faction
				HB_Core.TestReport("life: bed " + bed + " owner " + bed.GetActorOwner() + " / " + bed.GetFactionOwner() + ", she in household " + npc.IsInFaction(hh) + ", in use " + bed.IsFurnitureInUse())
				bed.Activate(npc)
				Utility.Wait(4.0)
				if npc.GetSleepState() == 0 && npc.GetSitState() == 0
					; she can't get into this one (some house mods' beds can't be reached): the next bed in the house is hers
					ObjectReference nb = HB_Core.LifeNextBed(npc)
					int[] li = HB_Core.LifeInfo(npc)
					if nb && li[1] >= 0
						if hh
							nb.SetFactionOwner(hh)
						endif
						LifeMarker(li[1], 1).MoveTo(nb)
						npc.EvaluatePackage()
					endif
					HB_Core.TestReport("life: can't get into " + bed + " - next bed " + nb)
				else
					HB_Core.TestReport("life: " + npc.GetDisplayName() + " lies down - sleep state " + npc.GetSleepState() + ", sitting " + npc.GetSitState())
				endif
			endif
		endif
		return
	elseif asAction == "home_unblock"
		if npc && !npc.IsInDialogueWithPlayer() && !OActor.IsInOStim(npc) && npc != holdNpc && !npc.IsInCombat()
			npc.SetDontMove(false)
			; (the DLL already put her back onto the navmesh)
			if afNum >= 2.0
				; blocked again: not the navmesh - she can't find the way out of her spot (a cupboard, a chair). A real path order
				; gets her loose (it does every time she comes to you); then her own package from free floor
				int[] linfo = HB_Core.LifeInfo(npc)
				int slot = -1
				if linfo.Length > 1 && linfo[0] == 3
					slot = linfo[1]
				endif
				ObjectReference mid = None
				if slot >= 0
					mid = LifeMarker(slot, 0)
				endif
				if mid
					HB_Core.TestReport("life: " + npc.GetDisplayName() + " way-blocked again (" + afNum as int + ") - walks to the middle of the house")
					npc.PathToReference(mid, 0.6)
				endif
			endif
			npc.EvaluatePackage()
			HB_Core.TestReport("life: " + npc.GetDisplayName() + " way-blocked - AI fresh (sit state " + npc.GetSitState() + ")")
		endif
		return   ; a quiet repair - never a reason to walk up to you and ask
	elseif asAction == "home_unstick"
		; her way to bed or hearth is blocked at home: she gets there anyway, like Skyrim moves people it can't walk (only her home routine - never toward you)
		if npc && !OActor.IsInOStim(npc) && !npc.IsInCombat() && npc != holdNpc
			int[] info = HB_Core.LifeInfo(npc)
			ObjectReference target = LifeMarker(info[1], afNum as int)
			if target && target.GetParentCell() == npc.GetParentCell()
				; beside it, on the side she came from (inside a bed's collision she would be stuck again) - then into the bed
				float dx = npc.GetPositionX() - target.GetPositionX()
				float dy = npc.GetPositionY() - target.GetPositionY()
				float len = Math.Sqrt(dx * dx + dy * dy)
				if len < 1.0
					len = 1.0
				endif
				npc.MoveTo(target, 150.0 * dx / len, 150.0 * dy / len, 0.0, true)   ; beside it (on her side), not onto a big bed
				HB_Core.SnapToNavmesh(npc)   ; beside a bed may be a wall: onto walkable floor
				ObjectReference furn = HB_Core.LifeSpot(npc, afNum as int)
				if afNum as int == 1 && furn
					furn.Activate(npc)
				endif
				npc.EvaluatePackage()
				HB_Core.TestReport("life: " + npc.GetDisplayName() + " way blocked - moved to " + afNum as int + ", distance " + npc.GetDistance(target))
			endif
		endif
		return
	elseif asAction == "work_on" || asAction == "work_off"
		LifeWork(npc, asAction == "work_on")
		return
	elseif asAction == "come_talk"
		; she has something to tell you: she walks up to you first, then she says it face to face
		if npc && npc.Is3DLoaded() && !OActor.IsInOStim(npc)
			npc.SetLookAt(player)
			Package work = HB_Core.WorkPackage(npc)
			if work
				ActorUtil.RemovePackageOverride(npc, work)   ; a moment for you, then back to work
			endif
			Approach(npc, player, 110.0)
			HB_Core.TestReport("come_talk: she stands " + npc.GetDistance(player) + " away")
			HB_Core.TalkNow(npc)
			Utility.Wait(5.0)
			npc.ClearLookAt()
			if work && HB_Core.AtWork(npc)
				ActorUtil.AddPackageOverride(npc, work, 100)
				npc.EvaluatePackage()
			endif
		endif
		HB_Core.SetBusy(false)
		return
	elseif asAction == "leave"
		LeaveFollower(npc)
		return
	elseif asAction == "rank"
		; Skyrim's relationship rank follows Heartbound: only raised - lowered only when she is over you / heartbroken
		if npc
			int code = afNum as int
			int want = code / 2
			int cur = npc.GetRelationshipRank(player)
			if want > cur || (code % 2 == 1 && cur > want && cur <= 4)
				npc.SetRelationshipRank(player, want)
				HB_Core.TestReport("relationship rank " + cur + " -> " + want)
			endif
			; OStim On Demand (optional): it keeps its lovers in its own faction - your partner here is its lover there too
			if Game.GetModByName("OOD.esp") != 255
				Faction oodLover = Game.GetFormFromFile(0xDAFBE1, "OOD.esp") as Faction
				Faction oodMet = Game.GetFormFromFile(0x538197, "OOD.esp") as Faction
				if oodLover && want >= 4 && !npc.IsInFaction(oodLover)
					npc.AddToFaction(oodLover)
					if oodMet
						npc.AddToFaction(oodMet)
					endif
					HB_Core.TestReport("ostim on demand: lover")
				elseif oodLover && code % 2 == 1 && want < 4 && npc.IsInFaction(oodLover)
					npc.RemoveFromFaction(oodLover)
					HB_Core.TestReport("ostim on demand: no longer lover")
				endif
			endif
		endif
		return
	elseif asAction == "flower"
		; a shy one never says it - you just find a rose in your pack
		Form rose = Game.GetFormFromFile(0x810, "Herzensband.esp")
		if rose
			player.AddItem(rose, 1, true)
		endif
		return
	elseif asAction == "furniture"
		OnPlayerFurniture(akSender as ObjectReference)
		return
	elseif asAction == "meet_spot" || asAction == "meet_home"
		SetupMeeting(npc, afNum as int)
		return
	elseif asAction == "meet_prepare"
		PrepareMeeting(npc)
		return
	elseif asAction == "meet_arrived"
		npc.SetDontMove(false)
		if HB_Core.GetMeetingType() != 1
			SetDateMode(4, player)
		endif
		npc.SetLookAt(player)
		; she sees you come in and walks up to you - she speaks once she stands in front of you
		if !Approach(npc, player, 110.0) && npc.GetDistance(player) > 300.0
			HB_Core.MeetingNotYet()   ; try again in a moment, once she can reach you
			HB_Core.SetBusy(false)
			return
		endif
		HB_Core.TestReport("meeting: she speaks at distance " + npc.GetDistance(player))
		if !HB_Core.Ask(npc, "meet_arrived")
			FinishInitiative(npc, "meet_arrived", "a")
		endif
		return
	elseif asAction == "meet_release"
		ReleaseMeeting(npc)
		return
	elseif asAction == "meet_fetch"
		FetchToMeeting(npc, afNum as int)
		return
	endif
	if !npc
		HB_Core.SetBusy(false)
		return
	endif
	; walk up to the player first - close enough to talk, like any Skyrim conversation
	if !Approach(npc, player, 110.0)
		npc.ClearLookAt()
		HB_Core.SetBusy(false)
		return
	endif
	if asAction == "strip"
		StripFor(npc)
	endif
	if !HB_Core.Ask(npc, asAction)
		FinishInitiative(npc, asAction, "a")   ; automatic (settings)
		ReleaseHold(npc, "done")
	endif
EndEvent

; ------------------------------------------------------------------ she undresses in front of you
Form[] stripped
Actor strippedBy

Function StripFor(Actor npc)
	stripped = new Form[32]
	strippedBy = npc
	int n = 0
	int slot = 0x00000001
	int i = 0
	while i < 31
		Form f = npc.GetWornForm(slot)
		if f && (f as Armor) && stripped.Find(f) < 0
			stripped[n] = f
			n += 1
		endif
		slot = slot * 2
		i += 1
	endwhile
	npc.SetLookAt(player)
	Debug.SendAnimationEvent(npc, "IdleForceDefaultState")
	i = 0
	while i < n
		npc.UnequipItem(stripped[i], false, true)
		Utility.Wait(0.35)
		i += 1
	endwhile
EndFunction

Function Redress(Actor npc)
	if !npc || npc != strippedBy || !stripped
		return
	endif
	int i = 0
	while i < stripped.Length
		if stripped[i]
			npc.EquipItem(stripped[i], false, true)
			Utility.Wait(0.2)
		endif
		i += 1
	endwhile
	strippedBy = None
EndFunction

Event OnHBPrompt(string asEvent, string asArg, float afNum, Form akSender)
	if HB_Core.IsOff()   ; (1.1) prepared for removal
		return
	endif
	int p = StringUtil.Find(asArg, ":")
	if p < 0
		return
	endif
	Actor npc = akSender as Actor
	HB_Core.TestReport("prompt answer " + asArg)
	FinishInitiative(npc, StringUtil.Substring(asArg, 0, p), StringUtil.Substring(asArg, p + 1))
	ReleaseHold(npc, "answered")
	if npc && npc != holdNpc && ourThread < 0 && !OActor.IsInOStim(npc)
		Lock(npc, false)   ; she asked without being held (or the hold already ended): the question is answered, she is free
	endif
EndEvent

Function FinishInitiative(Actor npc, string act, string ans)
	if !npc
		HB_Core.SetBusy(false)
		return
	endif
	if act == "hug" || act == "kiss"
		if ans == "a"
			HB_Core.Attempt(npc, "i_" + act)
			StartScene(npc, act, None)
			return
		endif
	elseif act == "embrace" || act == "hands" || act == "carry"
		if ans == "a"
			HB_Core.Attempt(npc, "i_hug")
			StartScene(npc, act, None)
			return
		endif
	elseif act == "sit_comfort"
		if ans == "a"
			StartScene(npc, "embrace", None)
			return
		endif
	elseif act == "sit_rain"
		if ans == "a"
			StartScene(npc, "hug", None)
			return
		endif
	elseif act == "sit_sunset"
		if ans == "a"
			HB_Core.Attempt(npc, "i_kiss")
			StartScene(npc, "kiss", None)
			return
		endif
	elseif act == "sit_room"
		if ans == "a"
			GoToRoom(npc)
			return
		endif
	elseif act == "sit_mara"
		if ans == "a"
			if HB_Core.Attempt(npc, "propose") == 1
				StartScene(npc, "kiss", None)
				return
			endif
		endif
	elseif act == "confess" || act == "claim" || act == "npc_propose" || act == "summon"
		if ans == "a"
			StartScene(npc, "kiss", None)
			return
		endif
	elseif act == "worry"
		if ans == "a"
			HB_Core.Attempt(npc, "i_hug")
			StartScene(npc, "hug", None)
			return
		endif
	elseif act == "reunion"
		if ans == "a"
			HB_Core.Attempt(npc, "i_reunion")
			StartScene(npc, "hug", None)
			return
		elseif ans == "x"
			HB_Core.Attempt(npc, "i_reunion")
		endif
	elseif act == "strip"
		if ans == "a"
			HB_Core.Attempt(npc, "i_sex")
			StartScene(npc, "sex", None)
			strippedBy = None
			return
		endif
		Utility.Wait(2.0)
		Redress(npc)
	elseif act == "sex"
		if ans == "a"
			HB_Core.Attempt(npc, "i_sex")
			StartScene(npc, "sex", None)
			return
		endif
	elseif act == "gift"
		if ans == "a"
			NpcGivesGift(npc)
		else
			HB_Core.Say(npc, "gift_keep")
		endif
	elseif act == "bed_join"
		if ans == "a"
			StartScene(npc, "cuddle", ourFurn)
			return
		elseif ans == "x"
			StartScene(npc, "sex", ourFurn)
			return
		endif
	elseif act == "sleep_cuddle"
		if ans == "a"
			SleepTogether(npc, true)
		elseif ans == "x"
			StartScene(npc, "sex", ourFurn)
			return
		endif
	elseif act == "sleep_after"
		if ans == "a"
			SleepTogether(npc, true)
		elseif ans == "x"
			StartScene(npc, "cuddle", ourFurn)   ; (1.4) "just lie here a while": cuddling in the bed, then {he} asks again
			return
		endif
	elseif act == "meet_arrived"
		if ans == "a"
			HB_Core.MeetingDone(npc, 1)
			meetSex = true
			ObjectReference f = MeetingFurniture(npc)
			StopMeetQuest(npc)
			StartScene(npc, "sex", f)
			return
		elseif ans == "x"
			HB_Core.MeetingDone(npc, 1)
			StopMeetQuest(npc)
			StartScene(npc, "kiss", None)
			return
		else
			HB_Core.MeetingDone(npc, 0)
			StopMeetQuest(npc)
		endif
	endif
	if act == "fr_plus_ask" && ans == "a"
		; (1.1) the best friend asked - "why not, but we stay friends": right now
		StartScene(npc, "sex", None)
		return
	endif
	; confront, admire_approach, proposition, date_invite: the DLL did the rest
	npc.ClearLookAt()
	HB_Core.SetBusy(false)
EndFunction

Actor walkNpc
ObjectReference walkTarget
float walkDist
bool walking

Event OnHBWalk(string asEvent, string asArg, float afNum, Form akSender)
	if HB_Core.IsOff()   ; (1.1) prepared for removal
		return
	endif
	Actor npc = walkNpc
	ObjectReference target = walkTarget
	int calls = 0
	while walking && npc && npc.GetDistance(target) > walkDist + 60.0 && calls < 12
		npc.PathToReference(target, 0.6)
		calls += 1
		if walking && npc.GetDistance(target) > walkDist + 60.0
			Utility.Wait(0.4)
		endif
	endwhile
EndEvent

Actor holdNpc = None

; THE rule: while Heartbound works with someone, its package holds her (in front of you, facing you);
; she goes back to her own AI only when Heartbound is really finished with her
Function Hold(Actor npc)
	if holdNpc && holdNpc != npc
		ReleaseHold(holdNpc, "someone else now")
	endif
	Quest comeQ = Game.GetFormFromFile(0x81A, "Herzensband.esp") as Quest
	if comeQ
		if !comeQ.IsRunning()
			comeQ.Start()
		endif
		ReferenceAlias comer = comeQ.GetAliasById(0) as ReferenceAlias
		if comer && comer.GetActorReference() != npc
			comer.ForceRefTo(npc)
		endif
	endif
	holdNpc = npc
	npc.SetLookAt(player)
	TakeOver(npc, true)
	HB_Core.HoldStarted(npc)
EndFunction

; the conversation lock, like Skyrim's own dialogue: Skyrim's "DoNothing" package on top of everything -
; no idles, no wandering, no package of hers; she only stands and looks at you
bool locking = false

Function Lock(Actor npc, bool on)
	Package still = Game.GetFormFromFile(0x961, "Herzensband.esp") as Package   ; HB_PkgStill (built on DoNothing)
	if !still
		return
	endif
	if on && (npc.GetSitState() != 0 || npc.GetSleepState() != 0)
		; in a chair, on a bar stool, in bed: like Skyrim's dialogue she stays where she is and only looks at you -
		; a still package would tear her out of the furniture and leave her standing in the bed / on the stool
		npc.SetLookAt(player)
		HB_Core.DialogueLock(npc, true)
		return
	endif
	if on
		Scene sc = npc.GetCurrentScene()
		if sc
			sc.Stop()
		endif
		Package come = Game.GetFormFromFile(0x81B, "Herzensband.esp") as Package
		ActorUtil.RemovePackageOverride(npc, come)   ; standing still now, not walking to you - two wishes make her jitter
		ActorUtil.AddPackageOverride(npc, still, 100, 1)
		npc.SetDontMove(true)
		npc.SetLookAt(player)
		HB_Core.DialogueLock(npc, true)
	else
		ActorUtil.RemovePackageOverride(npc, still)
		npc.SetDontMove(false)
		HB_Core.DialogueLock(npc, false)
	endif
	npc.EvaluatePackage()
EndFunction

; nothing outranks us while Heartbound has her: out of any running vanilla scene (applause, audiences, chatter),
; and our package as a PapyrusUtil override on top of every quest alias and her own AI
Function TakeOver(Actor npc, bool withPackage)
	Scene sc = npc.GetCurrentScene()
	if sc
		HB_Core.TestReport("take over: " + npc.GetDisplayName() + " leaves scene " + sc)
		sc.Stop()
	endif
	Package come = Game.GetFormFromFile(0x81B, "Herzensband.esp") as Package
	if come
		if withPackage
			ActorUtil.AddPackageOverride(npc, come, 100, 1)
		else
			ActorUtil.RemovePackageOverride(npc, come)
		endif
	endif
	npc.EvaluatePackage()
EndFunction

; scene time: OStim drives her; our package steps aside but she stays ours (holdNpc kept, no release)
Function SuspendHold(Actor npc)
	if holdNpc != npc
		return
	endif
	if OActor.IsInOStim(npc)
		npc.SetDontMove(true)   ; (1.2.6) first: OStim's hold stays, whatever the alias change below makes her AI think
	endif
	Quest comeQ = Game.GetFormFromFile(0x81A, "Herzensband.esp") as Quest
	if comeQ
		ReferenceAlias comer = comeQ.GetAliasById(0) as ReferenceAlias
		if comer && comer.GetActorReference() == npc
			comer.Clear()
		endif
	endif
	; (1.2.6) OStim holds her in the scene with "don't move" and a long glide to her place beside you. The usual release
	; (SetDontMove(false), EvaluatePackage) undid that hold, and her own AI pulled her out of the embrace - she stood next
	; to you hugging thin air (Nexus: "Position error when hugging animation is called"). So only Heartbound's own things
	; come off here; "don't move" and her AI stay as OStim set them, OStim gives them back after the scene.
	Package still = Game.GetFormFromFile(0x961, "Herzensband.esp") as Package
	Package come = Game.GetFormFromFile(0x81B, "Herzensband.esp") as Package
	if still
		ActorUtil.RemovePackageOverride(npc, still)
	endif
	if come
		ActorUtil.RemovePackageOverride(npc, come)
	endif
	HB_Core.DialogueLock(npc, false)
	Scene sc = npc.GetCurrentScene()
	if sc
		sc.Stop()   ; no vanilla scene idles (applause) break into the animation
	endif
EndFunction

; the conversation lock: no package that moves her - she stays where she stands, turned to you
Function HoldInPlace(Actor npc)
	if holdNpc && holdNpc != npc
		ReleaseHold(holdNpc, "someone else now")
	endif
	holdNpc = npc
	npc.SetLookAt(player)
	HB_Core.HoldStarted(npc)
EndFunction

; let her go back to her own day - only when the conversation / scene is really over
Function ReleaseHold(Actor npc, string why)
	if !holdNpc || (npc && npc != holdNpc)
		return
	endif
	if why != "goodbye said" && why != "watchdog" && (OActor.IsInOStim(holdNpc) || ourThread >= 0)
		return   ; a scene runs: she is only free after it, once she has said goodbye
	endif
	if why != "menu closed" && why != "goodbye said" && why != "watchdog" && HB_Core.TalkingTo(holdNpc)
		HB_Core.TestReport("hold kept (" + why + "): you are still talking to " + holdNpc.GetDisplayName())
		return   ; you are talking with her: she stays until the dialogue closes
	endif
	Actor h = holdNpc
	holdNpc = None
	HB_Core.HoldEnded(h)
	Quest comeQ = Game.GetFormFromFile(0x81A, "Herzensband.esp") as Quest
	if comeQ
		ReferenceAlias comer = comeQ.GetAliasById(0) as ReferenceAlias
		if comer && comer.GetActorReference() == h
			comer.Clear()
		endif
	endif
	Lock(h, false)
	h.ClearLookAt()
	Package come = Game.GetFormFromFile(0x81B, "Herzensband.esp") as Package
	if come
		ActorUtil.RemovePackageOverride(h, come)
	endif
	h.EvaluatePackage()
	HB_Core.TestReport("hold released (" + why + "), she stands " + h.GetDistance(player) + " away")
EndFunction

bool Function Approach(Actor npc, ObjectReference target, float dist)
	if !npc.Is3DLoaded() || npc.IsInCombat() || player.IsInCombat()
		HB_Core.TestReport("approach skipped: loaded " + npc.Is3DLoaded() + " combat " + npc.IsInCombat())
		return false
	endif
	; a conversation lock still being set up (the quick dialogue you just closed with a choice) must finish first,
	; or it would pin her right after we freed her
	float lw = Utility.GetCurrentRealTime()
	while locking && Utility.GetCurrentRealTime() - lw < 3.0
		Utility.Wait(0.1)
	endwhile
	Lock(npc, false)   ; she may be locked in a conversation: to come over she must be free to walk
	npc.SetLookAt(player)
	if npc.GetSitState() == 3 && npc.GetDistance(target) < 260.0
		return true   ; she sits right next to you: she asks from her seat
	endif
	; she comes over to you - no request from across the room. The walking runs on its own thread
	; (Skyrim's path call can give up at once or hang); here we only watch that she really gets closer.
	walkNpc = npc
	walkTarget = target
	walkDist = dist
	walking = true
	; to you: an AI package walks her up on her own, like anyone in Skyrim who wants a word with you
	Quest comeQ = Game.GetFormFromFile(0x81A, "Herzensband.esp") as Quest
	ReferenceAlias comer = None
	if target == player && comeQ
		if !comeQ.IsRunning()
			comeQ.Start()
		endif
		comer = comeQ.GetAliasById(0) as ReferenceAlias
	endif
	if comer
		comer.ForceRefTo(npc)
		TakeOver(npc, true)
	else
		SendModEvent("HB_Walk")   ; to a bed or a spot: the path call
	endif
	float best = npc.GetDistance(target)
	float lastGain = Utility.GetCurrentRealTime()
	float started = lastGain
	float nudged = started
	int nudges = 0
	; progress = she is on her way: getting closer OR walking at all (a path around a fire pit or a table first leads away)
	float px = npc.GetPositionX()
	float py = npc.GetPositionY()
	float bestAt = started
	while walking && npc.GetDistance(target) > dist + 60.0 && Utility.GetCurrentRealTime() - started < 60.0 && Utility.GetCurrentRealTime() - lastGain < 12.0 && !player.IsInCombat()
		Utility.Wait(0.5)
		float d = npc.GetDistance(target)
		float mx = npc.GetPositionX() - px
		float my = npc.GetPositionY() - py
		bool moving = mx * mx + my * my > 400.0   ; more than 20 units since the last look
		px = npc.GetPositionX()
		py = npc.GetPositionY()
		if d < best - 25.0
			best = d
			bestAt = Utility.GetCurrentRealTime()
			lastGain = bestAt
		elseif moving && Utility.GetCurrentRealTime() - bestAt < 10.0 && npc.GetCurrentPackage() == (Game.GetFormFromFile(0x81B, "Herzensband.esp") as Package)
			lastGain = Utility.GetCurrentRealTime()   ; she walks under our package (a detour): leave her be - but not for ever
		elseif Utility.GetCurrentRealTime() - lastGain > 3.0 && Utility.GetCurrentRealTime() - nudged > 3.0
			; stuck: make her AI think again (a chair, a door, another package) - and say what holds her
			nudged = Utility.GetCurrentRealTime()
			nudges += 1
			Lock(npc, false)   ; a conversation lock that came in late must not pin her
			if comer
				TakeOver(npc, true)
			endif
			if nudges >= 2 || (comer && npc.GetCurrentPackage() != (Game.GetFormFromFile(0x81B, "Herzensband.esp") as Package))
				SendModEvent("HB_Walk")   ; the package does not bring her: walk her over directly (she walks, nobody is moved)
			endif
			HB_Core.TestReport("approach: " + npc.GetDisplayName() + " not getting closer (" + d + "), sit state " + npc.GetSitState() + ", package " + npc.GetCurrentPackage() + ", overrides " + ActorUtil.CountPackageOverride(npc) + ", scene " + npc.GetCurrentScene() + ", ai " + npc.IsAIEnabled())
		endif
	endwhile
	walking = false
	bool arrived = npc.GetDistance(target) <= dist + 120.0 && !player.IsInCombat() && !npc.IsInCombat()
	if comer && arrived
		; she stays in front of you until the whole thing is over (question, answer, scene, goodbye)
		Hold(npc)
	elseif comer
		comer.Clear()
		TakeOver(npc, false)
	endif
	HB_Core.TestReport("approach (" + (comer != None) + " package) took " + (Utility.GetCurrentRealTime() - started) + " s, distance " + npc.GetDistance(target))
	if npc.GetDistance(target) > dist + 120.0 || player.IsInCombat() || npc.IsInCombat()
		HB_Core.TestReport("approach failed, distance " + npc.GetDistance(target) + ", sit state " + npc.GetSitState() + ", package " + npc.GetCurrentPackage() + ", come package was " + (Game.GetFormFromFile(0x81B, "Herzensband.esp") as Package))
		return false
	endif
	return true
EndFunction

; ------------------------------------------------------------------ faces
Event OnHBFace(string asEvent, string asMood, float afSecs, Form akSender)
	if HB_Core.IsOff()   ; (1.1) prepared for removal
		return
	endif
	Actor a = akSender as Actor
	if !a || a == player || !a.Is3DLoaded() || OActor.IsInOStim(a)
		return
	endif
	int mood = 2
	int strength = 60
	int look = 0
	if asMood == "love"
		strength = 85
		look = 15
	elseif asMood == "blush"
		strength = 50
		look = 45
	elseif asMood == "longing"
		strength = 40
	elseif asMood == "sad" || asMood == "hurt"
		mood = 3
		strength = 70
		look = 35
	elseif asMood == "angry" || asMood == "jealous"
		mood = 0
		strength = 70
	elseif asMood == "annoyed"
		mood = 0
		strength = 40
	elseif asMood == "disgust"
		mood = 6
		strength = 55
	elseif asMood == "puzzled"
		mood = 5
		strength = 60
	endif
	a.SetExpressionOverride(mood, strength)
	if look > 0
		MfgConsoleFunc.SetPhonemeModifier(a, 1, 8, look)
	endif
	Utility.Wait(afSecs)
	if !OActor.IsInOStim(a)
		a.ClearExpressionOverride()
		if look > 0
			MfgConsoleFunc.SetPhonemeModifier(a, 1, 8, 0)
		endif
	endif
EndEvent

Event OnHBNotify(string asEvent, string asText, float afNum, Form akSender)
	if HB_Core.IsOff()   ; (1.1) prepared for removal
		return
	endif
	Debug.Notification(asText)
EndEvent

; ------------------------------------------------------------------ OStim
; she rented a room: she takes your hand, a short fade, and you are both at the bed upstairs
Function GoToRoom(Actor npc)
	ObjectReference bed = OFurniture.FindFurnitureOfType("doublebed", player, 4500.0, 400.0)
	if !bed
		bed = FindBed(player, 4500.0)
	endif
	if !bed
		HB_Core.Say(npc, "nobed")
		npc.ClearLookAt()
		HB_Core.SetBusy(false)
		return
	endif
	if ourThread >= 0 && OThread.IsRunning(ourThread)
		OThread.Stop(ourThread)
		Utility.Wait(1.5)
	endif
	HB_Core.Note(npc, "to_room")
	ImageSpaceModifier fadeIn = Game.GetForm(0xF756D) as ImageSpaceModifier
	ImageSpaceModifier hold = Game.GetForm(0xF756E) as ImageSpaceModifier
	ImageSpaceModifier back = Game.GetForm(0xF756F) as ImageSpaceModifier
	if fadeIn
		fadeIn.Apply()
		Utility.Wait(1.8)
		fadeIn.PopTo(hold)
	endif
	; both stand next to the bed - not on it (a bed you lie in is "going to sleep" for other mods); OStim puts you into it
	npc.MoveTo(player)
	Utility.WaitMenuMode(0.3)
	player.MoveTo(bed, 0.0, 0.0, 0.0, false)
	npc.MoveTo(bed, 0.0, 0.0, 0.0, false)
	player.SetPosition(player.GetPositionX() - 90.0 * Math.Sin(bed.GetAngleZ() + 90.0), player.GetPositionY() - 90.0 * Math.Cos(bed.GetAngleZ() + 90.0), bed.GetPositionZ())
	npc.SetPosition(player.GetPositionX() + 40.0, player.GetPositionY(), bed.GetPositionZ())
	Utility.WaitMenuMode(0.8)
	if hold
		hold.PopTo(back)
	endif
	HB_Core.TestReport("room: at bed " + bed.GetFormID())
	StartScene(npc, "sex", bed)
EndFunction

; the scene the player ticked for this moment (Settings > Choose scenes); "" = Heartbound decides
string Function MyScene(string kind)
	string mine = HB_Core.UserScene(kind)
	if mine == ""
		return ""
	endif
	string[] parts = StringUtil.Split(mine, "|")
	if parts.Length > 1 || OMetadata.GetName(parts[0]) == ""
		HB_Core.TestReport("my scene " + mine + " skipped (needs furniture or not installed)")
		return ""
	endif
	HB_Core.TestReport("my scene for " + kind + ": " + parts[0])
	return parts[0]
EndFunction

; hand-picked tender moments from OStim Romance Expansion (OARE), when installed
string Function PickNamed(string kind, bool ff)
	; two women: the tender scenes of Night-blooming Violets come first
	if ff
		string nb = ""
		if kind == "embrace"
			nb = "MNBVStandingHug,MNBVStandingHug2"
		elseif kind == "hands"
			nb = "MNBVHoldingHands,MNBVHoldingHandsKissHand"
		elseif kind == "kiss"
			nb = "MNBVHoldingHandsKiss"
		endif
		if nb != "" && Utility.RandomInt(0, 2) > 0
			string got = PickFromCsv(nb)
			if got != ""
				return got
			endif
		endif
	endif
	string csv
	if kind == "embrace"
		csv = "OARE_GentleEmbrace,OARE_StandingEmbraceCute,OARE_StandingHandOnHeadCuddle,OARE_HugFromBehind,OARE_CuddleFromBehind,OARE_HoldingChinHug,OARE_HeadCaress"
	elseif kind == "hands"
		csv = "OARE_StandingHandHolding,OARE_StandingTwoHandsHolding,OARE_HoldHandFromBehind"
	elseif kind == "carry"
		csv = "OARE_PrincessCarryEmbrace,OARE_PrincessCarryHandOnFace,OARE_PrincessCarryKiss,OARE_PrincessCarryNeckKiss"
	elseif kind == "kiss"
		csv = "OARE_HoldingChinKiss,OARE_StandingTwoHandsHoldingKiss,OARE_OutstretchedArmsKiss,OARE_StandingEmbraceKiss,OARE_HoldingWaistKiss"
	else
		return ""
	endif
	return PickFromCsv(csv)
EndFunction

string Function PickFromCsv(string csv)
	string[] list = StringUtil.Split(csv, ",")
	int i = Utility.RandomInt(0, list.Length - 1)
	int n = 0
	while n < list.Length
		string f = list[(i + n) % list.Length]
		if OMetadata.GetName(f) != ""
			return f
		endif
		n += 1
	endwhile
	return ""
EndFunction

string Function PickTender(Actor[] acts, string kind)
	string[] fixed
	if kind == "kiss"
		fixed = new string[4]
		fixed[0] = "OARE_StandingEmbraceKiss"
		fixed[1] = "OARE_HoldingWaistKiss"
		fixed[2] = "OARE_StandingKiss"
		fixed[3] = "OARE_CheekKiss"
	else
		fixed = new string[2]
		fixed[0] = "OARE_StandingHug"
		fixed[1] = "OARE_StandingEmbrace"
	endif
	; (1.2.8) Nexus: with no scenes picked by hand, hugs and kisses found nothing - the same words as Settings > Choose scenes
	; (that list knows "cuddling", "embracing", "kissingneck" ... and scene tags), not only "hug" and "kissing"
	string actType = "kissing,frenchkissing,kissingneck,kissingcheek,kissinghand,kissingforehead"
	if kind == "hug"
		actType = "hug,hugging,cuddling,embracing,holding"
	endif
	int tries = 0
	while tries < 10
		string s = OLibrary.GetRandomSceneWithAnyActionCSV(acts, actType)
		if s != "" && !OMetadata.IsTransition(s) && OMetadata.FindAnyActionCSV(s, SexActions) < 0 && OMetadata.FindAnyActionCSV(s, GropeActions) < 0
			return s
		endif
		tries += 1
	endwhile
	if kind == "hug"   ; packs that mark a hug only by a scene tag
		tries = 0
		while tries < 6
			string s = OLibrary.GetRandomSceneWithAnySceneTagCSV(acts, "hug,hugging,cuddling,embracing")
			if s != "" && !OMetadata.IsTransition(s) && OMetadata.FindAnyActionCSV(s, SexActions) < 0 && OMetadata.FindAnyActionCSV(s, GropeActions) < 0
				return s
			endif
			tries += 1
		endwhile
	endif
	int i = Utility.RandomInt(0, fixed.Length - 1)
	int n = 0
	while n < fixed.Length
		string f = fixed[(i + n) % fixed.Length]
		if OMetadata.GetName(f) != ""
			return f
		endif
		n += 1
	endwhile
	if kind == "hug"
		return PickTender(acts, "kiss")
	endif
	return ""
EndFunction

ObjectReference Function FindBed(ObjectReference center, float radius)
	ObjectReference b = OFurniture.FindFurnitureOfType("doublebed", center, radius, 200.0)
	if !b
		b = OFurniture.FindFurnitureOfType("bed", center, radius, 200.0)
	endif
	return b
EndFunction

; the place decides the scene: at home bed > bench > chair > table, outside a wall > bench > table, else standing
ObjectReference Function ChooseFurniture(Actor npc)
	ObjectReference f
	if player.IsInInterior()
		f = FindBed(player, 2500.0)
		if !f
			f = OFurniture.FindFurnitureOfType("bench", player, 1200.0, 150.0)
		endif
		if !f
			f = OFurniture.FindFurnitureOfType("chair", player, 1000.0, 150.0)
		endif
		if !f
			f = OFurniture.FindFurnitureOfType("table", player, 1000.0, 150.0)
		endif
	else
		f = OFurniture.FindFurnitureOfType("wall", player, 1500.0, 250.0)
		if !f
			f = OFurniture.FindFurnitureOfType("bench", player, 1500.0, 250.0)
		endif
		if !f
			f = OFurniture.FindFurnitureOfType("table", player, 1200.0, 250.0)
		endif
		if !f
			f = OFurniture.FindFurnitureOfType("bedroll", player, 1500.0, 250.0)
		endif
	endif
	return f
EndFunction

; (1.2.5) a start animation OStim would take for these actors: the "idle" or "intro" scenes it starts with -
; standing ones without furniture, lying ones in a bed, any for other furniture
; strict: only the kind OStim itself looks for ("intro" when its MCM option "Use intro scenes" is on, else "idle")
string Function SexStartScene(Actor[] acts, string ftype, bool strict = true)
	string tags = "idle,intro"
	if strict
		tags = "idle"
		GlobalVariable intro = Game.GetFormFromFile(0xDA1, "OStim.esp") as GlobalVariable   ; OStimUseIntroScenes
		if intro && intro.GetValue() != 0.0
			tags = "intro"
		endif
	endif
	if ftype == "" || ftype == "none"
		return OLibrary.GetRandomSceneWithAnySceneTagAndAnyMultiActorTagForAnyCSV(acts, tags, "standing")
	endif
	return OLibrary.GetRandomFurnitureSceneWithAnySceneTagCSV(acts, ftype, tags)
EndFunction

; did OStim really put us into the scene? It waits for dialogue to close and builds the scene first: up to 10 s
bool Function SceneBegan(Actor npc)
	int i = 0
	while i < 20
		if OActor.IsInOStim(player) && OActor.IsInOStim(npc)
			return true
		endif
		Utility.Wait(0.5)
		i += 1
	endwhile
	return false
EndFunction

; (1.4) user: in a kiss scene the player kept the helmet on (tender scenes undress nothing). Helmets and hoods come off for
; the kiss - the player's and {his} - and go back on when the scene ends
Armor[] helmSaved
Actor[] helmWho

Function HelmetsOff(Actor npc)
	helmSaved = new Armor[4]
	helmWho = new Actor[4]
	Keyword helmet = Game.GetForm(0x6C0EE) as Keyword   ; ArmorHelmet
	Keyword hood = Game.GetForm(0x10CD11) as Keyword     ; ClothingHead
	Actor[] who = new Actor[2]
	who[0] = player
	who[1] = npc
	int n = 0
	int w = 0
	while w < 2
		int m = 1
		while m <= 2   ; slot 30 (head), slot 31 (hair: hoods)
			Armor ar = who[w].GetWornForm(m) as Armor
			; (1.4) the same helmet in slots 30 and 31 counts once per person - but both may wear the same kind
			if ar && !(n > 0 && helmSaved[n - 1] == ar && helmWho[n - 1] == who[w]) && ((helmet && ar.HasKeyword(helmet)) || (hood && ar.HasKeyword(hood)))
				helmSaved[n] = ar
				helmWho[n] = who[w]
				who[w].UnequipItem(ar, false, true)
				n += 1
			endif
			m += 1
		endwhile
		w += 1
	endwhile
	HB_Core.TestReport("kiss: " + n + " helmet(s) off")
EndFunction

Function HelmetsOn()
	if !helmSaved
		return
	endif
	int i = 0
	while i < helmSaved.Length
		if helmSaved[i] && helmWho[i] && helmWho[i].GetItemCount(helmSaved[i]) > 0
			helmWho[i].EquipItem(helmSaved[i], false, true)
		endif
		i += 1
	endwhile
	helmSaved = None
	helmWho = None
EndFunction

Function StartScene(Actor npc, string kind, ObjectReference furn)
	; (1.2.6) never start a scene inside a menu (inventory, map ...): OStim building a scene under a paused menu froze the game
	int menuWait = 0
	while Utility.IsInMenuMode() && menuWait < 240
		Utility.WaitMenuMode(0.5)
		menuWait += 1
	endwhile
	if menuWait > 0
		HB_Core.TestReport("scene " + kind + " waited " + (menuWait / 2) + " s for a menu to close")
	endif
	if Utility.IsInMenuMode()
		HB_Core.SetBusy(false)
		ReleaseHold(npc, "watchdog")
		Lock(npc, false)
		return
	endif
	if OActor.IsInOStim(player) || OActor.IsInOStim(npc)
		HB_Core.SetBusy(false)
		return
	endif
	npc.SetDontMove(false)   ; out of the conversation lock - OStim positions her now
	; OStim puts everyone back where they stood before the scene - so she comes over first,
	; otherwise she would vanish back across the room the moment the kiss ends
	if !furn && kind != "sex" && kind != "cuddle" && npc.GetDistance(player) > 220.0
		if !Approach(npc, player, 110.0)
			; never pull her across the room into the scene: if she cannot reach you, there is no scene
			HB_Core.TestReport("scene " + kind + ": she could not come over, distance " + npc.GetDistance(player) + " - no scene")
			HB_Core.SetBusy(false)
			ReleaseHold(npc, "watchdog")
			Lock(npc, false)
			return
		endif
	endif
	; during the animation she belongs to OStim alone (our package off, so no idle of hers - applause, a wave - breaks
	; into it); Heartbound still owns her: right after the scene Linger takes her back until she has said goodbye
	; she stays held (still package) until OStim has really taken her - see OnOStimStart; otherwise
	; her own day package walks her off in the ~2 s OStim needs to build the scene
	Actor[] acts = new Actor[2]
	acts[0] = player
	acts[1] = npc
	int b
	bool letOStim = false   ; (1.4) OStim's own furniture choice (its MCM: use furniture + select furniture)
	if kind == "kiss" || kind == "hug" || kind == "embrace" || kind == "hands" || kind == "carry"
		string s = MyScene(kind)   ; the player's own choice first (Settings > Choose scenes)
		if s == "" && kind != "hug" && (kind != "kiss" || Utility.RandomInt(0, 1) == 0)
			s = PickNamed(kind, player.GetActorBase().GetSex() == 1 && npc.GetActorBase().GetSex() == 1 && !OActor.HasSchlong(player) && !OActor.HasSchlong(npc))   ; (1.2.7) futa: not a scene for two women
		endif
		if s == ""
			string base = kind
			if kind != "kiss"
				base = "hug"
			endif
			s = PickTender(acts, base)
		endif
		if s == ""
			HB_Core.Note(npc, "no_scene")
			npc.ClearLookAt()
			HB_Core.SetBusy(false)
			ReleaseHold(npc, "watchdog")   ; no scene after all: the kept hold ends here
			return
		endif
		HB_Core.TestReport("tender " + kind + " -> " + s)
		tenderScene = s
		b = OThreadBuilder.Create(acts)
		OThreadBuilder.SetStartingAnimation(b, s)
		OThreadBuilder.NoUndressing(b)
		if kind == "kiss"
			HelmetsOff(npc)   ; (1.4) user: a helmet stayed on for the kiss - it comes off, and back on afterwards
		endif
		OThreadBuilder.NoFurniture(b)
		OThreadBuilder.NoAutoMode(b)   ; tender stays tender: no drifting into other scenes
		OThreadBuilder.NoPlayerControl(b)   ; (1.2.7) Nexus: OStim's navigation led from a hug or kiss on into sex scenes
		OThreadBuilder.SetDuration(b, Utility.RandomFloat(14.0, 20.0))
	elseif kind == "dance"
		; Heartbound Animations: the romantic ballroom dances (tag "heartbound", stand-alone scenes)
		string s = MyScene("dance")
		if s == ""
			s = OLibrary.GetRandomSceneWithAllSceneTagsCSV(acts, "dance,heartbound")
		endif
		if s == ""
			s = OLibrary.GetRandomSceneWithAllSceneTagsCSV(acts, "dance,romantic")
		endif
		if s == ""
			HB_Core.Note(npc, "no_dance")
			HB_Core.SetBusy(false)
			ReleaseHold(npc, "watchdog")   ; no scene after all: the kept hold ends here
			return
		endif
		b = OThreadBuilder.Create(acts)
		OThreadBuilder.SetStartingAnimation(b, s)
		OThreadBuilder.NoUndressing(b)
		OThreadBuilder.NoFurniture(b)
		OThreadBuilder.NoAutoMode(b)
		OThreadBuilder.NoPlayerControl(b)   ; (1.2.7) a dance stays a dance
		OThreadBuilder.SetDuration(b, Utility.RandomFloat(35.0, 50.0))
	elseif kind == "cuddle"
		string ftype = "bed"
		if furn
			ftype = OFurniture.GetFurnitureType(furn)
		endif
		string s = ""
		; the player's own cuddle scene - it may need a bed or bench of its own
		string mine = HB_Core.UserScene("cuddle")
		if mine != ""
			string[] parts = StringUtil.Split(mine, "|")
			if OMetadata.GetName(parts[0]) != ""
				if parts.Length < 2
					s = parts[0]
					furn = None
				elseif furn && OFurniture.GetFurnitureType(furn) == parts[1]
					s = parts[0]
				else
					ObjectReference f2 = OFurniture.FindFurnitureOfType(parts[1], player, 2500.0, 200.0)
					if f2
						s = parts[0]
						furn = f2
					endif
				endif
			endif
			HB_Core.TestReport("my cuddle scene " + mine + " -> " + s)
		endif
		if s == ""
			s = OLibrary.GetRandomFurnitureSceneWithAnyActionCSV(acts, ftype, "cuddling,spooning")
		endif
		if s == "" && ftype != "bed"
			s = OLibrary.GetRandomFurnitureSceneWithAnyActionCSV(acts, "bed", "cuddling,spooning")
		endif
		if s == ""
			s = OLibrary.GetRandomSceneWithAnyActionCSV(acts, "cuddling,spooning")
			furn = None
		endif
		if s == ""
			HB_Core.Note(npc, "no_scene")
			HB_Core.SetBusy(false)
			ReleaseHold(npc, "watchdog")   ; no scene after all: the kept hold ends here
			return
		endif
		b = OThreadBuilder.Create(acts)
		if furn
			OThreadBuilder.SetFurniture(b, furn)
		else
			OThreadBuilder.NoFurniture(b)
		endif
		OThreadBuilder.SetStartingAnimation(b, s)
		if !furn || !IsBed(furn)
			OThreadBuilder.NoUndressing(b)   ; in bed armor comes off (OStim undresses and dresses again afterwards) - standing or on a bench you stay dressed
		endif
		HB_Core.TestReport("cuddle undress " + (furn && IsBed(furn)))
		OThreadBuilder.SetDuration(b, 45.0)
	else
		if !furn
			; (1.4) Nexus: "I don't get to choose the place like usual - it defaults to the nearest bed or wall". With OStim's
			; furniture selection on, OStim asks the player as with its own scenes; otherwise Heartbound picks as before
			GlobalVariable useF = Game.GetFormFromFile(0xDA6, "OStim.esp") as GlobalVariable   ; OStimUseFurniture
			GlobalVariable selFurn = Game.GetFormFromFile(0xDA7, "OStim.esp") as GlobalVariable   ; OStimSelectFurniture
			if useF && selFurn && useF.GetValue() != 0.0 && selFurn.GetValue() != 0.0
				letOStim = true
				HB_Core.TestReport("scene sex: OStim's furniture selection is on - OStim asks where")
			else
				furn = ChooseFurniture(npc)
			endif
		endif
		; (1.2.5) OStim only starts on furniture it has a start animation for, with these two: no such animation in the
		; player's packs (a chair, a wall, a bench ...) and the scene silently failed ("no starting animation found")
		if furn && SexStartScene(acts, OFurniture.GetFurnitureType(furn)) == ""
			HB_Core.TestReport("scene sex: no start animation for " + OFurniture.GetFurnitureType(furn) + " - without furniture")
			furn = None
		endif
		b = OThreadBuilder.Create(acts)
		if furn
			OThreadBuilder.SetFurniture(b, furn)
		elseif !letOStim
			OThreadBuilder.NoFurniture(b)
		endif
		; who leads (1.1): their page, the setting for two women, a Commanding nature - otherwise OStim decides
		int leads = HB_Core.GetStat(npc, "leads") as int
		; (1.2.7) futa (Nexus wish): of two women exactly one has a schlong - she takes the male part, or OStim only ever
		; found scenes for two women
		if player.GetActorBase().GetSex() == 1 && npc.GetActorBase().GetSex() == 1
			bool pS = OActor.HasSchlong(player)
			bool nS = OActor.HasSchlong(npc)
			if pS != nS
				if nS
					leads = 1
				else
					leads = 0
				endif
				HB_Core.TestReport("scene futa: " + leads + " leads (schlong)")
			endif
		endif
		if leads >= 0
			Actor[] dom = new Actor[1]
			if leads == 1
				dom[0] = npc
			else
				dom[0] = player
			endif
			OThreadBuilder.SetDominantActors(b, dom)
		endif
		HB_Core.TestReport("scene leads " + leads)
	endif
	OThreadBuilder.SetMetadataCSV(b, "herzensband,hb_" + kind)
	ApplyCameraDefault()
	ourKind = kind
	ourPartner = npc
	ourFurn = furn
	; OStim would ask "who else joins?" and "dom or sub?" - Heartbound already knows (all restored when the scene ends)
	QuietOStim(npc)
	ourThread = OThreadBuilder.Start(b)
	HB_Core.TestReport("scene " + kind + " thread " + ourThread)
	; who leads is a wish, never a wall: OStim had no scene for it with these two - the same scene again, OStim chooses
	if ourThread < 0 && kind == "sex" && (HB_Core.GetStat(npc, "leads") as int) >= 0
		b = OThreadBuilder.Create(acts)
		if furn
			OThreadBuilder.SetFurniture(b, furn)
		elseif !letOStim
			OThreadBuilder.NoFurniture(b)
		endif
		OThreadBuilder.SetMetadataCSV(b, "herzensband,hb_" + kind)
		ourThread = OThreadBuilder.Start(b)
		HB_Core.TestReport("scene " + kind + " again without a lead: thread " + ourThread)
	endif
	; (1.2.5) with the player OStim answers at once and only then looks for the start animation: when it finds none it
	; just says "no starting animation found" and nothing starts. So look whether the scene really began - if not,
	; once more without furniture and without a lead, with a start scene Heartbound picked and checked itself
	if ourThread >= 0 && kind == "sex" && !SceneBegan(npc)
		string s2 = SexStartScene(acts, "none", false)   ; given as the start scene, any idle or intro scene works
		HB_Core.TestReport("scene sex did not begin - again without furniture and lead: " + s2)
		furn = None
		ourFurn = None
		ourThread = -1
		if s2 != ""
			b = OThreadBuilder.Create(acts)
			OThreadBuilder.SetStartingAnimation(b, s2)
			OThreadBuilder.NoFurniture(b)
			OThreadBuilder.SetMetadataCSV(b, "herzensband,hb_" + kind)
			ourThread = OThreadBuilder.Start(b)
			if ourThread >= 0 && !SceneBegan(npc)
				ourThread = -1
			endif
		endif
		HB_Core.TestReport("scene sex second try: thread " + ourThread)
	endif
	if letOStim && ourThread >= 0 && furn == None
		ourFurn = OThread.GetFurniture(ourThread)   ; where the player chose: a bed there asks "fall asleep together?" afterwards
		HB_Core.TestReport("scene sex: OStim chose " + ourFurn)
	endif
	if ourThread < 0
		HelmetsOn()
		ourKind = ""
		tenderScene = ""
		RestoreOStim()
		HB_Core.Note(npc, "no_scene")
		HB_Core.SetBusy(false)
		ReleaseHold(npc, "watchdog")   ; no scene after all: the kept hold ends here
		return
	endif
	; tender scenes and dances end when their time is up - even if a scene has no natural end
	if kind != "sex" && kind != "cuddle"
		watchThread = ourThread
		if kind == "dance"
			RegisterForSingleUpdate(55.0)
		else
			RegisterForSingleUpdate(24.0)
		endif
	endif
	; Heartbound leads intimate scenes itself: OStim's auto mode, no picking by hand
	; (1.5) "by nature and mood": the partner decides whether {he} takes over - or leaves the controls to you
	int autoSet = HB_Core.GetSetting("sexAuto") as int
	if kind == "sex" && autoSet > 0
		Utility.Wait(1.0)
		if autoSet == 1 || HB_Core.GetStat(npc, "autolead") >= 1.0
			OThread.StartAutoMode(ourThread)
			HB_Core.TestReport("scene lead: partner takes over (auto mode " + OThread.IsInAutoMode(ourThread) + ")")
		else
			OThread.StopAutoMode(ourThread)
			HB_Core.TestReport("scene lead: you lead (auto mode " + OThread.IsInAutoMode(ourThread) + ")")
		endif
	endif
EndFunction

; (1.2.4) OVirginity Reflowered: its "IsVirgin" value (StorageUtil, 1 yes / 0 no / -1 not rolled yet) is only READ,
; once at the start of the player's scene and once at the end - Heartbound never sets or rolls it. A 1 (or a -1 that
; OVirginity rolled during the scene and put on its list) that became 0 means: a first time, in this scene.
Actor[] virgActs
int[] virgVal
bool[] virgListed
bool virgOn = false   ; a snapshot of this scene exists (arrays are never set to None: that is a Papyrus error)
int virgN = 0

; ---------------------------------------------------------------- (1.2.5) Fertility Mode Reloaded
; its events carry mother, father (and its tracking index); a miscarriage or a baby lost in a fight only the mother
Event OnFMRConception(Form akMother, Form akFather, int aiIndex)
	HB_Core.Fertility(akMother as Actor, akFather as Actor, 1)
EndEvent

Event OnFMRBirth(Form akMother, Form akFather, int aiIndex)
	HB_Core.Fertility(akMother as Actor, akFather as Actor, 2)
EndEvent

Event OnFMRAbort(Form akMother, Form akFather, int aiIndex)
	HB_Core.Fertility(akMother as Actor, akFather as Actor, 3)
EndEvent

Event OnFMRCancelled(Form akMother, Form akFather, int aiIndex)
	HB_Core.Fertility(akMother as Actor, akFather as Actor, 4)
EndEvent

Event OnFMRMiscarriage(Form akMother, string asReason)
	HB_Core.Fertility(akMother as Actor, None, 3)
EndEvent

Event OnFMRBabyDeath(Form akCarrier, string asReason)
	HB_Core.Fertility(akCarrier as Actor, None, 3)
EndEvent

; ---------------------------------------------------------------- (1.2.8) Being Female NG
; mother first, then up to three possible fathers; a birth and a stillbirth come once per child (Heartbound counts a child once)
Event OnBFConception(Form akMother, int aiChildCount, Form akFather0, Form akFather1, Form akFather2)
	if akFather0
		HB_Core.Fertility(akMother as Actor, akFather0 as Actor, 1)
	endif
	if akFather1 && akFather1 != akFather0
		HB_Core.Fertility(akMother as Actor, akFather1 as Actor, 1)
	endif
	if akFather2 && akFather2 != akFather0 && akFather2 != akFather1
		HB_Core.Fertility(akMother as Actor, akFather2 as Actor, 1)
	endif
EndEvent

Event OnBFBirth(Form akMother, Form akFather, Form akBaby, string asBabyName, int aiBabySex)
	HB_Core.Fertility(akMother as Actor, akFather as Actor, 2)
EndEvent

Event OnBFStillbirth(Form akMother, Form akFather)
	HB_Core.Fertility(akMother as Actor, akFather as Actor, 3)
EndEvent

Event OnBFAbort(Form akMother, Form akFather, int aiState, string asReason)
	if asReason == "stillbirth"   ; comes as its own Stillbirth event too
		return
	elseif asReason == "abortion"
		HB_Core.Fertility(akMother as Actor, akFather as Actor, 4)
	else
		HB_Core.Fertility(akMother as Actor, akFather as Actor, 3)
	endif
EndEvent

bool Function VirginityOn()
	return Game.IsPluginInstalled("OVirginity.esp")
EndFunction

bool Function VirginListed(Actor a)
	return StorageUtil.StringListFind(None, "ovirginity_virginities_taken_list", a.GetActorBase().GetName()) >= 0
EndFunction

Function VirginitySnapshot(int tid, string asJson)
	virgOn = false
	if !VirginityOn()
		return
	endif
	Actor[] acts = OThread.GetActors(tid)
	if !acts || acts.Length == 0
		acts = OJSON.GetActors(asJson)
	endif
	HB_Core.TestReport("ovirginity snapshot: " + acts.Length + " actors")
	virgActs = new Actor[10]
	virgVal = new int[10]
	virgListed = new bool[10]
	virgN = acts.Length
	if virgN > 10
		virgN = 10
	endif
	int i = 0
	while i < virgN
		virgActs[i] = acts[i]
		if acts[i]
			virgVal[i] = StorageUtil.GetIntValue(acts[i], "IsVirgin", -1)
			virgListed[i] = VirginListed(acts[i])
		endif
		HB_Core.TestReport("ovirginity start: " + acts[i].GetDisplayName() + " IsVirgin " + virgVal[i] + " listed " + virgListed[i])
		i += 1
	endwhile
	virgOn = true
EndFunction

; OVirginity can be slow: in a big load order its scene event was handled half a minute late, after the scene had
; ended. So the values of the scene are kept (late*), checked at once and then again every 3 s for up to 90 s in
; an event of its own - the goodbye after the scene never waits for it.
Actor[] lateActs
int[] lateVal
bool[] lateListed
bool[] lateTold
int lateN = 0
bool lateOurs = false
int lateGen = 0

bool Function VirginityLost(int i)
	Actor a = lateActs[i]
	if !a || lateTold[i] || lateVal[i] == 0 || StorageUtil.GetIntValue(a, "IsVirgin", -1) != 0
		return false
	endif
	return lateVal[i] == 1 || (!lateListed[i] && VirginListed(a))
EndFunction

; anyone who may still lose it in this scene: was a virgin (or not rolled yet) and nothing reported yet
bool Function VirginityPending()
	int i = 0
	while i < lateN
		if lateActs[i] && !lateTold[i] && lateVal[i] != 0 && StorageUtil.GetIntValue(lateActs[i], "IsVirgin", -1) != 0
			return true
		endif
		i += 1
	endwhile
	return false
EndFunction

; tells Heartbound about each first time not reported yet - {his}, yours or both. speakLater: {his} words come while
; lingering (our own scene, checked right at its end)
Function VirginityReport(bool speakLater)
	int pi = -1
	bool mine = false
	int i = 0
	while i < lateN
		if lateActs[i] == player
			pi = i
			mine = VirginityLost(i)
		endif
		i += 1
	endwhile
	bool[] lost = new bool[10]
	i = 0
	while i < lateN
		lost[i] = lateActs[i] && lateActs[i] != player && VirginityLost(i)
		i += 1
	endwhile
	i = 0
	while i < lateN
		if lateActs[i] && lateActs[i] != player
			int bits = 0
			if lost[i]
				bits += 1
				lateTold[i] = true
			endif
			if mine
				bits += 2
			endif
			if bits
				HB_Core.TestReport("ovirginity: first time with " + lateActs[i].GetDisplayName() + " bits " + bits)
				HB_Core.FirstTime(lateActs[i], bits, !(speakLater && lateActs[i] == ourPartner))
			endif
		endif
		i += 1
	endwhile
	if mine && pi >= 0
		lateTold[pi] = true
	endif
EndFunction

; the scene is over
Function VirginityCheck(bool ours)
	if !virgOn
		return
	endif
	virgOn = false
	lateActs = virgActs
	lateVal = virgVal
	lateListed = virgListed
	lateTold = new bool[10]
	lateN = virgN
	lateOurs = ours
	lateGen += 1
	int i = 0
	while i < lateN
		if lateActs[i]
			HB_Core.TestReport("ovirginity end: " + lateActs[i].GetDisplayName() + " IsVirgin " + StorageUtil.GetIntValue(lateActs[i], "IsVirgin", -1) + " (start " + lateVal[i] + ")")
		endif
		i += 1
	endwhile
	VirginityReport(ours)
	if VirginityPending()
		SendModEvent("HB_VirginLate", "", lateGen as float)
	endif
EndFunction

Event OnVirginLate(string asEvent, string asArg, float afGen, Form akSender)
	int gen = afGen as int
	float t = 0.0
	while t < 90.0 && gen == lateGen && VirginityPending()
		Utility.Wait(3.0)
		t += 3.0
		if gen == lateGen
			VirginityReport(false)
		endif
	endwhile
	HB_Core.TestReport("ovirginity late check done after " + t + " s")
EndEvent

Event OnOStimStart(string asEvent, string asJson, float afThread, Form akSender)
	if afThread as int != 0
		return
	endif
	VirginitySnapshot(afThread as int, asJson)   ; first of all: OVirginity changes the value as soon as the scene gets there
	if HB_Core.IsOff()   ; (1.1) prepared for removal
		virgOn = false
		return
	endif
	HB_Core.TestReport("ostim thread start, our kind '" + ourKind + "' scene " + OJSON.GetScene(asJson))
	if holdNpc && ourKind != ""
		SuspendHold(holdNpc)   ; now OStim has her: hand over, Linger takes her back after the scene
	endif
	HB_Core.SetInScene(true)
	povMode = false
	Actor[] acts = OJSON.GetActors(asJson)
	int lvl = 2
	if ourKind == "kiss" || ourKind == "hug" || ourKind == "cuddle" || ourKind == "embrace" || ourKind == "hands" || ourKind == "carry" || ourKind == "dance"
		lvl = 1
	endif
	int i = 0
	while i < acts.Length
		if acts[i] && acts[i] != player
			HB_Core.ReportIntimacy(acts[i], lvl)
		endif
		i += 1
	endwhile
	if ourKind == "" || afThread as int != ourThread
		HB_Core.TestReport("camera: not our scene - OStim's own")   ; (1.4, Nexus) OStim's key, other mods: Heartbound keeps out
		return
	endif
	int cam = HB_Core.GetSetting("camDefault")
	if cam == 0
		return   ; OStim's own camera
	endif
	if HB_Core.SceneCameraByOther()
		; (1.2.5) OSpotlight films the scene: two mods moving the same free camera crashed (Nexus report)
		HB_Core.TestReport("camera left to OSpotlight")
		return
	endif
	HB_Core.TestReport("camera setting " + cam + " partner " + ourPartner)
	if cam == 2
		Utility.Wait(1.5)
		SetPov(true)
	else
		HB_Core.FrameScene(ourPartner)   ; waits for OStim's free camera; does nothing without one
	endif
EndEvent

; (1.2.7) Nexus: from a hug or kiss OStim's scene menu led on into sex scenes (OStim 7.5 ignores NoPlayerControl
; for the keys). A tender scene stays what it is: any other scene than the chosen one goes straight back to it.
Event OnOStimSceneChanged(string asEvent, string asScene, float afThread, Form akSender)
	if tenderScene == "" || (afThread as int) != ourThread || ourThread < 0
		return
	endif
	string now = OThread.GetScene(ourThread)
	if now == "" || now == tenderScene || OMetadata.IsTransition(now)
		return
	endif
	HB_Core.TestReport("tender scene left for " + now + " - back to " + tenderScene)
	OThread.WarpTo(ourThread, tenderScene)   ; straight back, no walk through other scenes
EndEvent

Event OnOStimEnd(string asEvent, string asJson, float afThread, Form akSender)
	if HB_Core.IsOff()   ; (1.1) prepared for removal
		return
	endif
	if afThread as int != 0
		return
	endif
	HB_Core.TestReport("ostim thread end, our kind '" + ourKind + "'")
	HelmetsOn()
	VirginityCheck(afThread as int == ourThread && ourKind == "sex" && ourPartner != None)   ; (1.2.4) before Linger: {his} words come from there
	RestoreOStim()
	HB_Core.EndSceneCamera()
	HB_Core.SetInScene(false)
	if povMode
		povMode = false
	endif
	string kind = ourKind
	Actor partner = ourPartner
	ObjectReference furn = ourFurn
	if afThread as int != ourThread || kind == ""
		; a scene started by someone else (OStim hotkey, other mods): count it for everyone involved
		kind = "sex"
		partner = None
		Actor[] acts = OJSON.GetActors(asJson)
		int i = 0
		while i < acts.Length
			if acts[i] && acts[i] != player
				HB_Core.SceneEnded(acts[i], "sex")
			endif
			i += 1
		endwhile
	endif
	ourThread = -1
	ourKind = ""
	tenderScene = ""
	if partner
		if kind == "sex"
			HB_Core.SceneEnded(partner, "sex")
			if meetSex
				meetSex = false
				HB_Core.SceneEnded(partner, "meeting")
			endif
		elseif kind == "cuddle"
			HB_Core.SceneEnded(partner, "cuddle")
		endif
		; (1.2.7) Post-Scene Aftercare: its bath comes first - {he} stays and bathes along
		if AftercareBath(partner)
			furn = None
		endif
		; in bed afterwards: fall asleep together?
		if furn && (kind == "sex" || kind == "cuddle") && IsBed(furn)
			Utility.Wait(2.0)
			string q = "sleep_after"
			if kind == "cuddle"
				q = "sleep_cuddle"
			endif
			int mode = HB_Core.GetSetting("sleepAfter")
			bool aftercare = Game.GetModByName("TMS_ImmersiveAftermath.esp") != 255
			if mode == 1 || (mode == 0 && (!aftercare || kind == "cuddle"))
				ourFurn = furn
				partner.SetLookAt(player)
				HB_Core.Say(partner, "bed_after")
				if HB_Core.Ask(partner, q)
					return   ; busy stays until the answer
				endif
			endif
		endif
		WaitPlayerFree()   ; (1.2.7) Aftercare may still have the player lying in bed or getting dressed
		Linger(partner, kind)
	endif
	if !OActor.IsInOStim(player)   ; a new scene may have begun while she lingered
		HB_Core.SetBusy(false)
	endif
EndEvent

; (1.2.7) Post-Scene Aftercare (TMS_ImmersiveAftermath.esp): after a scene in water it lets the player bathe (spell 0x801
; on the player while it runs). The partner stays, bathes along with the Bathing in Skyrim animations when they are
; there, and the time together counts (HB_Core.SceneEnded "bath", and in OStim Afterglow through HB_Milestone).
bool Function AftercareBath(Actor npc)
	if !npc || Game.GetModByName("TMS_ImmersiveAftermath.esp") == 255 || HB_Core.GetSetting("aftercare") == 0
		return false
	endif
	Spell bath = Game.GetFormFromFile(0x801, "TMS_ImmersiveAftermath.esp") as Spell
	float t = 0.0
	while bath && t < 4.0 && !player.HasSpell(bath)
		Utility.Wait(0.5)
		t += 0.5
	endwhile
	if !bath || !player.HasSpell(bath)
		return false
	endif
	Lock(npc, true)
	npc.SetLookAt(player)
	string anim = ""
	if npc.GetDistance(player) < 450.0
		if npc.GetActorBase().GetSex() == 1 && Game.GetModByName("Bathing in Skyrim.esp") != 255
			anim = "mzinBatheA5_T4"   ; Malignis, the long one (64 s) - stopped when the player is done
		elseif Game.GetModByName("Bathing in Skyrim.esp") != 255
			anim = "mzinBatheA4_S0"
		endif
	endif
	HB_Core.TestReport("aftercare bath: " + npc.GetDisplayName() + " stays, anim '" + anim + "'")
	if anim != ""
		Debug.SendAnimationEvent(npc, anim)
	endif
	t = 0.0
	while player.HasSpell(bath) && t < 90.0 && !npc.IsInCombat() && !player.IsInCombat()
		Utility.Wait(1.0)
		t += 1.0
	endwhile
	if anim != ""
		Debug.SendAnimationEvent(npc, "IdleForceDefaultState")
	endif
	HB_Core.TestReport("aftercare bath over after " + t + " s")
	if t >= 8.0
		HB_Core.SceneEnded(npc, "bath")
	endif
	return true
EndFunction

Function WaitPlayerFree()
	float t = 0.0
	while !Game.IsMovementControlsEnabled() && t < 30.0
		Utility.Wait(1.0)
		t += 1.0
	endwhile
EndFunction

; (1.2.7) Heartbound milestones -> OStim Afterglow (HB_Afterglow.psc)
Event OnHBMilestone(string asEvent, string asKind, float afNum, Form akSender)
	Actor npc = akSender as Actor
	if npc && !HB_Core.IsOff() && HB_Core.GetSetting("afterglow") != 0 && Game.GetModByName("OStimAfterglow.esp") != 255
		HB_Afterglow.Milestone(npc, asKind)
	endif
	if npc && !HB_Core.IsOff() && HB_Core.GetSetting("skyrimnet") != 0 && Game.GetModByName("SkyrimNet.esp") != 255
		HB_SkyrimNet.Milestone(npc, asKind)
	endif
EndEvent

; (1.2.7) Realmforge: a deed of the ruler (realm_founded, city_conquered, siege_lost ...) - partners care
Event OnRealmDeed(string asEvent, string asDeed, float afRealm, Form akSender)
	if !HB_Core.IsOff() && Game.IsPluginInstalled("Realmforge.esp")
		HB_Core.RealmDeed(asDeed)
	endif
EndEvent

; (1.2.7) SkyrimNet actions (SKSE/Plugins/SkyrimNet/external/ivarslegacy.heartbound/actions/*.yaml): its AI decided that
; {he} wants this - it runs as {his} own Heartbound initiative, so {he} asks and you decide
Function SN_Kiss(Actor akSpeaker)
	HB_Core.SkyrimNetDo(akSpeaker, "kiss")
EndFunction

Function SN_Hug(Actor akSpeaker)
	HB_Core.SkyrimNetDo(akSpeaker, "hug")
EndFunction

Function SN_Date(Actor akSpeaker)
	HB_Core.SkyrimNetDo(akSpeaker, "date_invite")
EndFunction

; afterwards she stays a moment with you, says something, says goodbye - only then her day goes on
Function Linger(Actor npc, string kind)
	if !npc || npc.IsDead() || npc.IsInCombat()
		return
	endif
	float secs = Utility.RandomFloat(10.0, 16.0)
	string line = "after_tender"
	if kind == "dance"
		line = "after_dance"
	elseif kind == "sex"
		secs = Utility.RandomFloat(18.0, 26.0)
		line = "after_sex"
	elseif kind == "dinner"
		secs = Utility.RandomFloat(12.0, 18.0)
		line = ""
	endif
	npc.SetLookAt(player)
	if holdNpc == npc
		Hold(npc)   ; ours again after the animation, until goodbye
	endif
	Lock(npc, true)   ; she stays beside you, facing you - no idle wandering off
	HB_Core.TestReport("linger " + kind + " " + secs + " s, she stands " + npc.GetDistance(player) + " away")
	float t = 0.0
	bool said = false
	while t < secs && !npc.IsInCombat() && !player.IsInCombat() && npc.GetDistance(player) < 600.0 && !OActor.IsInOStim(npc)
		Utility.Wait(1.0)
		t += 1.0
		if !said && line != "" && t >= 2.0
			HB_Core.Say(npc, line)
			said = true
		endif
	endwhile
	if !OActor.IsInOStim(npc) && !npc.IsInCombat() && npc.GetDistance(player) < 600.0
		HB_Core.Say(npc, "farewell")
		Utility.Wait(2.5)
	endif
	Lock(npc, false)
	npc.ClearLookAt()
	ReleaseHold(npc, "goodbye said")
	npc.EvaluatePackage()
	HB_Core.TestReport("linger done after " + t + " s")
EndFunction

bool Function IsBed(ObjectReference f)
	string t = OFurniture.GetFurnitureType(f)
	return t == "bed" || t == "doublebed" || t == "singlebed" || t == "bedroll"
EndFunction

; ------------------------------------------------------------------ camera (free camera by default, POV on the Herzensband key)
GlobalVariable Function OStimGlobal(int id)
	return Game.GetFormFromFile(id, "OStim.esp") as GlobalVariable
EndFunction

; (1.4, Nexus) OStim's "use free camera" is the player's own OStim setting: Heartbound turns it on for its own scene only
; and puts the player's value back when the scene ends. Before, it stayed on for good - also in scenes started with
; OStim's key, where a player who had switched it off got the actors moved away (under the map outside).
float freeCamSaved = -1.0
Function ApplyCameraDefault()
	int cam = HB_Core.GetSetting("camDefault")
	GlobalVariable useFree = OStimGlobal(0xDDE)
	if useFree && (cam == 1 || cam == 2)
		if freeCamSaved < 0.0
			freeCamSaved = useFree.GetValue()
		endif
		useFree.SetValue(1.0)
	endif
EndFunction

Function RestoreFreeCam()
	if freeCamSaved < 0.0
		return
	endif
	GlobalVariable useFree = OStimGlobal(0xDDE)
	if useFree
		useFree.SetValue(freeCamSaved)
	endif
	HB_Core.TestReport("ostim free camera back to " + freeCamSaved)
	freeCamSaved = -1.0
EndFunction

Function SetPov(bool pov)
	if pov == povMode
		return
	endif
	povMode = pov
	if pov
		HB_Core.EndSceneCamera()   ; leave Heartbound's free camera
		Utility.Wait(0.4)
		Game.ForceFirstPerson()
		HB_Core.Note(None, "cam_pov")
	else
		Game.ForceThirdPerson()
		Utility.Wait(0.3)
		HB_Core.FrameScene(ourPartner)   ; back to the free camera on the couple
		HB_Core.Note(None, "cam_free")
	endif
EndFunction

Function ToggleCamera()
	if HB_Core.SceneCameraByOther()
		return   ; (1.2.5) OSpotlight's own keys switch its camera and POV
	endif
	if OActor.IsInOStim(player)
		SetPov(!povMode)
	endif
EndFunction

; ------------------------------------------------------------------ gifts
Function DoGift(Actor npc)
	giftAlias.ForceRefTo(npc)
	npc.ShowGiftMenu(true, None, false, false)
	Utility.Wait(0.2)
	giftAlias.Clear()
	HB_Core.GiftDone(npc)
EndFunction

Function NpcGivesGift(Actor npc)
	int roll = Utility.RandomInt(0, 99)
	int id
	if roll < 25
		int r = Utility.RandomInt(0, 3)
		if r == 0
			id = 0x3B97C   ; silver ring
		elseif r == 1
			id = 0x9171B   ; silver necklace
		elseif r == 2
			id = 0x1CF2B   ; gold ring
		else
			id = 0x87835   ; gold necklace with gems
		endif
	elseif roll < 65
		int r = Utility.RandomInt(0, 4)
		if r == 0
			id = 0x45C28   ; lavender
		elseif r == 1
			id = 0x77E1C   ; blue mountain flower
		elseif r == 2
			id = 0x77E1D   ; red mountain flower
		elseif r == 3
			id = 0x77E1E   ; purple mountain flower
		else
			id = 0x889A2   ; dragon's tongue
		endif
	else
		int r = Utility.RandomInt(0, 2)
		if r == 0
			id = 0x64B3D   ; sweet roll
		elseif r == 1
			id = 0x64B38   ; honey nut treat
		else
			id = 0xC5349   ; alto wine
		endif
	endif
	Form gift = Game.GetForm(id)
	; one in three: a romantic Heartbound gift instead (rose, pralines, letter, locket)
	if Utility.RandomInt(0, 99) < 35
		int h = Utility.RandomInt(0, 9)
		int hid = 0x810
		if h >= 4 && h < 7
			hid = 0x811
		elseif h == 7 || h == 8
			hid = 0x812
		elseif h == 9
			hid = 0x814
		endif
		Form hf = Game.GetFormFromFile(hid, "Herzensband.esp")
		if hf
			gift = hf
		endif
	endif
	HB_Core.Say(npc, "npcgift")
	player.AddItem(gift, 1)
	HB_Core.Attempt(npc, "i_gift")
EndFunction

; ------------------------------------------------------------------ gestures (Fable style)
Function DoGesture(string kind)
	int idleId = 0x3EA32   ; wave
	if kind == "dance"
		idleId = 0xF7C8A
	elseif kind == "bow"
		idleId = 0xD8734
	elseif kind == "laugh"
		idleId = 0x75C5F
	elseif kind == "salute"
		idleId = 0xB240C
	endif
	if kind == "wink"
		; a wink is the face only: left eye closes for a moment, a little smile
		MfgConsoleFunc.SetPhonemeModifier(player, 1, 0, 100)
		MfgConsoleFunc.SetPhonemeModifier(player, 1, 13, 40)
		Utility.Wait(0.7)
		MfgConsoleFunc.SetPhonemeModifier(player, 1, 0, 0)
		Utility.Wait(1.0)
		MfgConsoleFunc.SetPhonemeModifier(player, 1, 13, 0)
		HB_Core.Gesture(kind)
		return
	endif
	if kind == "kisshand"
		; lips pursed while the hand goes up
		MfgConsoleFunc.SetPhonemeModifier(player, 0, 12, 80)
	endif
	bool played = player.PlayIdle(Game.GetForm(idleId) as Idle)
	if !played && kind == "salute"
		played = player.PlayIdle(Game.GetForm(0xD8734) as Idle)   ; no salute possible right now: a bow instead
	endif
	HB_Core.TestReport("gesture " + kind + " idle " + idleId + " played " + played)
	Utility.Wait(2.0)
	if kind == "kisshand"
		MfgConsoleFunc.SetPhonemeModifier(player, 0, 12, 0)
	endif
	HB_Core.Gesture(kind)
	if kind == "dance"
		Utility.Wait(4.0)
		player.PlayIdle(Game.GetForm(0x86840) as Idle)
	endif
EndFunction

; ------------------------------------------------------------------ bed (Go To Bed: lying down without sleeping)
; (1.2.5) in a seat or lying in bed. Go To Bed lies you down as "sitting", Sleep in Bed SKSE as "sleeping" (like NPCs in bed):
; GetSitState alone is 0 for the second one
bool Function InFurniture(Actor a)
	return a.GetSitState() != 0 || a.GetSleepState() != 0
EndFunction

Function OnPlayerFurniture(ObjectReference f)
	if !f || !HB_Core.GetSetting("bed")
		HB_Core.SetBusy(false)
		return
	endif
	string t = OFurniture.GetFurnitureType(f)
	if !(t == "doublebed" || t == "bed" || (t == "singlebed" && !HB_Core.GetSetting("bedDoubleOnly")) || (t == "bedroll" && !HB_Core.GetSetting("bedDoubleOnly")))
		HB_Core.SetBusy(false)
		return
	endif
	float lay = Utility.GetCurrentGameTime()
	Utility.Wait(Utility.RandomFloat(3.0, 7.0))
	if !InFurniture(player)
		HB_Core.SetBusy(false)
		return
	endif
	; (1.4) Nexus: "when I wake up, my lover always asks me if I want to sleep". Sleep in Bed and similar mods open the sleep
	; menu as you lie down - the wait above only ran out after you had slept. Slept (or waited) since lying down, or woke
	; up less than an hour ago: nobody asks to join you now
	float since = (Utility.GetCurrentGameTime() - lay) * 24.0
	if since > 0.5 || (lastSleepEnd >= 0.0 && (Utility.GetCurrentGameTime() - lastSleepEnd) * 24.0 < 1.0)
		HB_Core.TestReport("bed: you slept since lying down (" + since + " h) - nobody asks to join you")
		HB_Core.SetBusy(false)
		return
	endif
	Actor[] partners = HB_Core.GetBedPartners()
	int i = 0
	while i < partners.Length
		Actor npc = partners[i]
		if npc && npc.GetSleepState() != 0 && npc.GetDistance(f) < 250.0
			; (1.2.5) already lying in this bed (Sleep in Bed SKSE sends spouses and followers there itself): nothing to ask
			HB_Core.SetBusy(false)
			return
		endif
		if npc && !OActor.IsInOStim(npc) && npc.Is3DLoaded()
			ourFurn = f
			npc.SetLookAt(player)
			; (1.2.5) to you, not to the bed: our come package walks her up even when her own AI package (an inn's
			; sandbox) wins over a path call - and you lie in that bed
			if Approach(npc, player, 180.0) && InFurniture(player)
				if !HB_Core.Ask(npc, "bed_join")
					FinishInitiative(npc, "bed_join", "a")
				endif
				return
			endif
			npc.ClearLookAt()
		endif
		i += 1
	endwhile
	HB_Core.SetBusy(false)
EndFunction

; (1.4) Nexus: falling asleep together only faded out and moved the clock - no level up, no Rested, and Survival Mode or
; Sunhelm counted the night as awake (starving, thirsty and tired at once). Now it is Skyrim's own sleep: its sleep menu
; opens (you pick the hours), and OnSleepStop makes it the night together with {him}
Function SleepTogether(Actor npc, bool untilMorning)
	HB_Core.TestReport("sleep together with " + npc.GetDisplayName())
	sleepWith = npc
	float t0 = Utility.GetCurrentGameTime()
	if !HB_Core.OpenSleepMenu()
		sleepWith = None   ; Skyrim says why (enemies near, in combat ...)
		npc.ClearLookAt()
		HB_Core.SetBusy(false)
		return
	endif
	Utility.Wait(0.5)   ; game time: runs on only once the sleep menu is closed again
	bool slept = lastSleepStart >= t0
	HB_Core.TestReport("sleep together: menu closed, slept " + slept)
	if !slept && sleepWith == npc   ; the menu was closed without sleeping: nothing happened
		sleepWith = None
	endif
	npc.ClearLookAt()
	HB_Core.SetBusy(false)
EndFunction

Event OnSleepStart(float afSleepStartTime, float afDesiredSleepEndTime)
	; (1.2.5) remember whether you lay in bed when you fell asleep: Sleep in Bed SKSE gets you up when you wake
	sleptInBed = InFurniture(player)
	lastSleepStart = Utility.GetCurrentGameTime()
EndEvent

Event OnSleepStop(bool abInterrupted)
	lastSleepEnd = Utility.GetCurrentGameTime()
	bool inBed = sleptInBed || InFurniture(player)
	sleptInBed = false
	if HB_Core.IsOff()   ; (1.1) prepared for removal
		return
	endif
	; (1.4) asleep together through Heartbound's question: Skyrim's own sleep, the night is with {him}
	Actor together = sleepWith
	sleepWith = None
	if together
		if together.GetDistance(player) < 1500.0
			Spell comfort0 = Game.GetForm(0xCDA1D) as Spell
			if comfort0
				comfort0.Cast(player, player)
			endif
			HB_Core.SceneEnded(together, "night")
			HB_Core.Note(together, "lovers_comfort")
			HB_Core.Say(together, "morning")
		endif
		return
	endif
	; normal sleep (wait menu in bed with Go To Bed or Sleep in Bed): a partner close by makes it a night together
	if abInterrupted || !inBed
		return
	endif
	Actor[] partners = HB_Core.GetBedPartners()
	if partners.Length > 0 && partners[0] && partners[0].GetDistance(player) < 800.0 && HB_Core.GetStage(partners[0]) >= 4
		Spell comfort = Game.GetForm(0xCDA1D) as Spell
		if comfort
			comfort.Cast(player, player)
		endif
		HB_Core.SceneEnded(partners[0], "night")
		HB_Core.Say(partners[0], "morning")
	endif
EndEvent

; ------------------------------------------------------------------ meetings (the NPC picks the place; quest marker leads there)
Function SetupMeeting(Actor npc, int type)
	if !npc
		return
	endif
	ObjectReference spot = HB_Core.DateSpot(npc)   ; (1.2.5) a place another mod offers for this person (DateSpots\*.json)
	string place = ""
	if spot
		type = 0
		place = HB_Core.DateSpotName(spot)
	elseif type == 1
		spot = HB_Core.FindHomeDoor(npc)
		if spot
			Location l = spot.GetCurrentLocation()
			if l
				place = l.GetName()
			endif
		else
			type = 0
		endif
	endif
	if type == 0 && !spot
		spot = FindOutsideSpot(npc)
		Location l = spot.GetCurrentLocation()
		if l
			place = l.GetName()
		endif
	endif
	HB_Core.SetMeetingSpot(npc, spot, place, type)
	StartMeetQuest(npc, spot, type)
	if type == 1
		HB_Core.Say(npc, "meet_home")
	else
		HB_Core.Say(npc, "meet_wait")
	endif
EndFunction

; a lean spot at a house wall, a bit away from the busy places
ObjectReference Function FindOutsideSpot(Actor npc)
	ObjectReference center = player
	if player.IsInInterior()
		center = npc
	endif
	ObjectReference best = None
	if !center.IsInInterior()
		ObjectReference[] all = OFurniture.FindFurniture(2, center, 6000.0, 0.0)
		int i = 0
		int found = 0
		while i < all.Length
			if all[i] && OFurniture.GetFurnitureType(all[i]) == "wall"
				float d = all[i].GetDistance(center)
				if d > 1200.0
					found += 1
					if !best || Utility.RandomInt(0, found - 1) == 0
						best = all[i]
					endif
				elseif !best
					best = all[i]
				endif
			endif
			i += 1
		endwhile
	endif
	if best
		return best
	endif
	; nothing suitable: right here
	return npc.PlaceAtMe(Game.GetForm(0x3B), 1, true)
EndFunction

Function StartMeetQuest(Actor npc, ObjectReference spot, int type)
	if !meetQ
		return
	endif
	if meetQ.IsRunning()
		meetQ.Stop()
		Utility.Wait(0.3)
	endif
	SetDateMode(0, None)
	meetQ.Start()
	(meetQ.GetAliasById(0) as ReferenceAlias).ForceRefTo(npc)
	if spot
		(meetQ.GetAliasById(1) as ReferenceAlias).ForceRefTo(spot)
	endif
	if type == 1
		meetQ.SetObjectiveDisplayed(20, true)
	else
		meetQ.SetObjectiveDisplayed(10, true)
	endif
	meetQ.SetActive(true)
EndFunction

Function StopMeetQuest(Actor npc)
	if meetQ && meetQ.IsRunning()
		meetQ.SetObjectiveCompleted(10, true)
		meetQ.SetObjectiveCompleted(20, true)
		meetQ.Stop()
	endif
	SetDateMode(0, None)
	if npc
		npc.SetDontMove(false)
		HB_Core.OpenHome(npc, false)
	endif
EndFunction

; ------------------------------------------------------------------ date AI packages (Herzensband.esp)
; while she is in the Date alias of the meet quest, HB_DateMode picks her package:
; 0 her normal day, 1 wait at the spot, 2 follow you, 3 sleep near the bed marker, 4 stay close at the spot
Function SetDateMode(int m, ObjectReference at)
	GlobalVariable g = Game.GetFormFromFile(0x802, "Herzensband.esp") as GlobalVariable
	if !g
		return
	endif
	if at
		ObjectReference mk = Game.GetFormFromFile(0x804, "Herzensband.esp") as ObjectReference
		if m == 3
			mk = Game.GetFormFromFile(0x805, "Herzensband.esp") as ObjectReference
		endif
		if mk
			mk.MoveTo(at)
		endif
	endif
	g.SetValue(m)
	Actor npc = None
	if meetQ && meetQ.IsRunning()
		npc = (meetQ.GetAliasById(0) as ReferenceAlias).GetActorReference()
	endif
	if npc
		npc.EvaluatePackage()
	endif
EndFunction

Function RefreshMeetQuest()
	; after loading: quest and DLL must agree
	Actor npc = HB_Core.GetMeetingActor()
	int st = HB_Core.GetMeetingState()
	if st == 0 || !npc
		if meetQ && meetQ.IsRunning()
			meetQ.Stop()
		endif
		return
	endif
	if meetQ && !meetQ.IsRunning()
		StartMeetQuest(npc, HB_Core.GetMeetingSpot(), HB_Core.GetMeetingType())
	endif
EndFunction

Function PrepareMeeting(Actor npc)
	if !npc
		return
	endif
	if HB_Core.GetMeetingType() == 1
		; at home: she goes home by herself at night - leave the doors open for you
		HB_Core.OpenHome(npc, true)
		if !HB_Core.IsAtHome(npc) && !npc.Is3DLoaded()
			; unseen: she is simply already home (inside, behind her door)
		endif
		return
	endif
	ObjectReference spot = HB_Core.GetMeetingSpot()
	if !spot
		return
	endif
	; she leaves whatever she was doing: the alias package sends her to the spot and keeps her there
	if !npc.Is3DLoaded() || npc.GetParentCell() != spot.GetParentCell() && npc.GetDistance(player) > 4000.0
		npc.MoveTo(spot, 120.0, 0.0, 0.0)
	endif
	SetDateMode(1, spot)
EndFunction

ObjectReference Function MeetingFurniture(Actor npc)
	if HB_Core.GetMeetingType() == 1
		ObjectReference f = npc.GetFurnitureReference()
		if f && IsBed(f)
			return f
		endif
		return FindBed(npc, 2500.0)
	endif
	ObjectReference spot = HB_Core.GetMeetingSpot()
	if spot && OFurniture.GetFurnitureType(spot) == "wall"
		return spot
	endif
	return ChooseFurniture(npc)
EndFunction

; (1.4, Nexus) you wait at the meeting place, she is stuck somewhere (no way out, another cell): she comes over - out of your sight
Function FetchToMeeting(Actor npc, int type)
	if !npc || npc.IsDead() || npc.IsInCombat()
		return
	endif
	npc.SetDontMove(false)
	if type == 1
		; her home: she comes in behind you, as if from the next room
		float ang = player.GetAngleZ()
		npc.MoveTo(player, -350.0 * Math.Sin(ang), -350.0 * Math.Cos(ang), 0.0)
	else
		ObjectReference spot = HB_Core.GetMeetingSpot()
		if !spot
			return
		endif
		npc.MoveTo(spot, 120.0, 0.0, 0.0)
		SetDateMode(1, spot)
	endif
	npc.EvaluatePackage()
	HB_Core.TestReport("date: fetched, distance " + npc.GetDistance(player))
EndFunction

Function ReleaseMeeting(Actor npc)
	StopMeetQuest(npc)
	if npc
		npc.EvaluatePackage()
	endif
EndFunction

; ------------------------------------------------------------------ ORomance import
Function ImportORomance(bool verbose)
	Form[] objs = StorageUtil.debug_AllFloatObjs()
	int n = 0
	int i = 0
	while i < objs.Length
		Actor a = objs[i] as Actor
		if a && a != player
			float love = StorageUtil.GetFloatValue(a, "or_k_love", 0.0)
			float like = StorageUtil.GetFloatValue(a, "or_k_li", 0.0) - StorageUtil.GetFloatValue(a, "or_k_di", 0.0)
			float hate = StorageUtil.GetFloatValue(a, "or_k_hate", 0.0)
			int part = StorageUtil.GetIntValue(a, "or_k_part", 0)
			if love != 0.0 || like != 0.0 || part == 1
				HB_Core.ImportORomance(a, love, part, like, hate)
				n += 1
			endif
		endif
		i += 1
	endwhile
	objs = StorageUtil.debug_AllIntObjs()
	i = 0
	while i < objs.Length
		Actor a = objs[i] as Actor
		if a && a != player && StorageUtil.GetIntValue(a, "or_k_part", 0) == 1
			HB_Core.ImportORomance(a, StorageUtil.GetFloatValue(a, "or_k_love", 0.0), 1, 0.0, 0.0)
			n += 1
		endif
		i += 1
	endwhile
	HB_Core.MarkImported()
	if verbose || n > 0
		if n > 0
			HB_Core.Note(None, "imported")
		else
			HB_Core.Note(None, "import_none")
		endif
	endif
EndFunction

; ------------------------------------------------------------------ self-test (console: cgf "HB_Core.SelfTest" 0)
Function Rep(string t)
	HB_Core.TestReport(t)
EndFunction

string Function RefInfo(ObjectReference r)
	if !r
		return "none"
	endif
	return OFurniture.GetFurnitureType(r) + " at " + (r.GetDistance(player) as int) + " units"
EndFunction

Event OnHBTest(string asEvent, string asArg, float afNum, Form akSender)
	Actor npc = akSender as Actor
	if asArg == "helmet"   ; (1.4) self-test: an iron helmet on the player and on {him}
		Armor h = Game.GetForm(0x12E4D) as Armor
		player.AddItem(h, 1, true)
		player.EquipItem(h, false, true)
		if npc
			npc.AddItem(h, 1, true)
			npc.EquipItem(h, false, true)
		endif
		Utility.Wait(1.5)
		Rep("helmet on: player " + player.GetWornForm(0x1) + " / " + player.GetWornForm(0x2) + " | npc " + npc.GetWornForm(0x1) + " / " + npc.GetWornForm(0x2))
		return
	endif
	if asArg == "helmet_check"
		Rep("helmet now: player " + player.GetWornForm(0x1) + " / " + player.GetWornForm(0x2) + " | npc " + npc.GetWornForm(0x1) + " / " + npc.GetWornForm(0x2))
		return
	endif
	if asArg == "freecam_set"   ; (1.4) self-test: OStim's "use free camera" as a player may have it
		OStimGlobal(0xDDE).SetValue(afNum)
		HB_Core.TestReport("freecam set " + OStimGlobal(0xDDE).GetValue())
		return
	endif
	if asArg == "freecam_get"
		HB_Core.TestReport("freecam now " + OStimGlobal(0xDDE).GetValue())
		return
	endif
	if asArg == "foreign_scene" && npc   ; (1.4) self-test: a scene like OStim's own key starts it - not ours
		float px = player.GetPositionX()
		float py = player.GetPositionY()
		float pz = player.GetPositionZ()
		Actor[] acts = new Actor[2]
		acts[0] = player
		acts[1] = npc
		int b = OThreadBuilder.Create(acts)
		OThreadBuilder.NoFurniture(b)
		int tid = OThreadBuilder.Start(b)
		Utility.Wait(8.0)
		float dp = Math.Sqrt((player.GetPositionX() - px) * (player.GetPositionX() - px) + (player.GetPositionY() - py) * (player.GetPositionY() - py) + (player.GetPositionZ() - pz) * (player.GetPositionZ() - pz))
		HB_Core.TestReport("foreign scene thread " + tid + " in " + OActor.IsInOStim(player) + " player moved " + (dp as int) + " z " + ((player.GetPositionZ() - pz) as int) + " npc at " + (npc.GetDistance(player) as int) + " freecam " + OStimGlobal(0xDDE).GetValue())
		if tid >= 0
			OThread.Stop(tid)
		endif
		return
	endif
	if asArg == "stop_ostim"   ; (1.4) self-test: end a scene another mod started
		int t = OActor.GetThreadID(player)
		Rep("stop ostim: player thread " + t)
		if t >= 0
			OThread.Stop(t)
		endif
		return
	endif
	Rep("script alive, DLL version " + HB_Core.GetVersion() + ", meet quest " + (meetQ != None) + ", gift alias " + (giftAlias != None))
	Rep("interior " + player.IsInInterior() + ", location " + player.GetCurrentLocation())
	Rep("furniture: doublebed " + RefInfo(OFurniture.FindFurnitureOfType("doublebed", player, 4000.0, 0.0)) + " | bed " + RefInfo(OFurniture.FindFurnitureOfType("bed", player, 4000.0, 0.0)) + " | wall " + RefInfo(OFurniture.FindFurnitureOfType("wall", player, 6000.0, 0.0)) + " | bench " + RefInfo(OFurniture.FindFurnitureOfType("bench", player, 4000.0, 0.0)))
	Rep("OStim free cam key " + OStimGlobal(0xDEC).GetValueInt() + ", use free cam " + OStimGlobal(0xDDE).GetValueInt())
	if !npc
		Rep("no NPC nearby - scene checks skipped")
		return
	endif
	Actor[] acts = new Actor[2]
	acts[0] = player
	acts[1] = npc
	Rep("NPC " + npc.GetDisplayName() + " stage " + HB_Core.GetStage(npc) + " home door " + HB_Core.FindHomeDoor(npc) + " at home " + HB_Core.IsAtHome(npc))
	Rep("kiss scene: " + PickTender(acts, "kiss") + " | hug scene: " + PickTender(acts, "hug"))
	Rep("cuddle in bed: " + OLibrary.GetRandomFurnitureSceneWithAnyActionCSV(acts, "bed", "cuddling,spooning") + " | standing cuddle: " + OLibrary.GetRandomSceneWithAnyActionCSV(acts, "cuddling,spooning"))
	Rep("date AI: mode global " + (Game.GetFormFromFile(0x802, "Herzensband.esp") != None) + ", spot marker " + (Game.GetFormFromFile(0x804, "Herzensband.esp") != None) + ", packages " + (Game.GetFormFromFile(0x806, "Herzensband.esp") != None) + "/" + (Game.GetFormFromFile(0x809, "Herzensband.esp") != None))
	Rep("wall sex: " + OLibrary.GetRandomFurnitureSceneWithAnyActionCSV(acts, "wall", SexActions) + " | bench sex: " + OLibrary.GetRandomFurnitureSceneWithAnyActionCSV(acts, "bench", SexActions))
	Rep("outside spot would be: " + RefInfo(FindOutsideSpot(npc)))
	if asArg == "scene"
		HB_Core.SetBusy(true)
		StartScene(npc, "kiss", None)
		Rep("kiss started, thread " + ourThread)
	endif
EndEvent

; ------------------------------------------------------------------ a rejected companion leaves
Function LeaveFollower(Actor npc)
	if !npc
		return
	endif
	Quest df = Game.GetForm(0x750BA) as Quest
	if df
		int i = 0
		int n = df.GetNumAliases()
		while i < n
			ReferenceAlias ra = df.GetNthAlias(i) as ReferenceAlias
			if ra && ra.GetActorReference() == npc
				ra.Clear()
				GlobalVariable cnt = Game.GetForm(0xBCC98) as GlobalVariable
				if cnt
					cnt.SetValue(0)
				endif
			endif
			i += 1
		endwhile
	endif
	npc.SetPlayerTeammate(false)
	Faction ff = Game.GetForm(0x5C84E) as Faction
	if ff
		npc.RemoveFromFaction(ff)
	endif
	npc.SetActorValue("WaitingForPlayer", 0)
	npc.EvaluatePackage()
EndFunction

; ------------------------------------------------------------------ (1.1) prepare to uninstall
; Takes back everything Heartbound put into the world: its AI packages, the "follow me" faction, the quests that hold
; dates, residents and people walking up to you. Relationship values stay in the save but are never used again.
Function Uninstall()
	if OActor.IsInOStim(player)
		Debug.MessageBox(HB_Core.Tr("Finish the scene first, then prepare Heartbound for removal."))
		return
	endif
	HB_Core.SetOff(true)
	RestoreOStim()   ; OStim's own settings exactly as you had them
	if holdNpc
		ReleaseHold(holdNpc, "uninstall")
	endif
	Package come = Game.GetFormFromFile(0x81B, "Herzensband.esp") as Package
	Package still = Game.GetFormFromFile(0x961, "Herzensband.esp") as Package
	if come
		ActorUtil.RemoveAllPackageOverride(come)
	endif
	if still
		ActorUtil.RemoveAllPackageOverride(still)
	endif
	Faction fol = Game.GetFormFromFile(0x901, "Herzensband.esp") as Faction
	Actor[] who = HB_Core.KnownActors()
	int i = 0
	while i < who.Length
		Actor a = who[i]
		if a
			Package work = HB_Core.WorkPackage(a)
			if work
				ActorUtil.RemovePackageOverride(a, work)
			endif
			if fol && a.IsInFaction(fol)
				a.RemoveFromFaction(fol)
			endif
			a.ClearLookAt()
			a.EvaluatePackage()
		endif
		i += 1
	endwhile
	if giftAlias
		giftAlias.Clear()
	endif
	int[] qs = new int[3]
	qs[0] = 0x801
	qs[1] = 0x81A
	qs[2] = 0x900
	i = 0
	while i < qs.Length
		Quest q = Game.GetFormFromFile(qs[i], "Herzensband.esp") as Quest
		if q && q.IsRunning()
			q.Stop()
		endif
		i += 1
	endwhile
	HB_Core.SetBusy(false)
	HB_Core.TestReport("uninstall: " + who.Length + " people released")
	Debug.MessageBox(HB_Core.Tr("Heartbound is now switched off in this game.\n\nSave to a NEW save, quit, remove Heartbound and load that save.\n\nChanged your mind? Open Heartbound and switch it back on."))
EndFunction

; ------------------------------------------------------------------ dinner date at the inn
Function DinnerDate(Actor npc)
	if !npc || !meetQ || HB_Core.GetMeetingState() != 0
		HB_Core.TestReport("dinner skipped: meeting state " + HB_Core.GetMeetingState())
		return
	endif
	HB_Core.TestReport("dinner start")
	if meetQ.IsRunning()
		meetQ.Stop()
		Utility.Wait(0.3)
	endif
	meetQ.Start()
	HB_Core.TestReport("dinner quest running " + meetQ.IsRunning())
	(meetQ.GetAliasById(0) as ReferenceAlias).ForceRefTo(npc)
	SetDateMode(4, player)
	HB_Core.TestReport("dinner date mode set")
	; pay for the meal if you can
	MiscObject gold = Game.GetForm(0xF) as MiscObject
	if player.GetItemCount(gold) >= 20
		player.RemoveItem(gold, 20, true)
	endif
	; she takes a seat near you
	float waited = 0.0
	while waited < 20.0 && npc.GetSitState() != 3
		Utility.Wait(1.0)
		waited += 1.0
	endwhile
	HB_Core.TestReport("dinner seated " + (npc.GetSitState() == 3) + " after " + waited)
	Utility.Wait(4.0)
	ImageSpaceModifier fadeIn = Game.GetForm(0xF756D) as ImageSpaceModifier
	ImageSpaceModifier hold = Game.GetForm(0xF756E) as ImageSpaceModifier
	ImageSpaceModifier back = Game.GetForm(0xF756F) as ImageSpaceModifier
	if fadeIn
		fadeIn.Apply()
		Utility.Wait(1.8)
		fadeIn.PopTo(hold)
	endif
	HB_Core.TestReport("dinner faded " + (fadeIn != None))
	; the date counts before the clock moves: other mods (needs, exhaustion) may open a message box after the time skip
	HB_Core.SceneEnded(npc, "dinner")
	GlobalVariable hour = Game.GetForm(0x38) as GlobalVariable
	hour.SetValue(hour.GetValue() + 1.5)
	player.RestoreActorValue("Health", 200.0)
	player.RestoreActorValue("Stamina", 200.0)
	Utility.WaitMenuMode(1.0)
	if hold
		hold.PopTo(back)
	endif
	HB_Core.TestReport("dinner done, sat=" + (npc.GetSitState() == 3) + " waited " + waited)
	Linger(npc, "dinner")
	if meetQ.IsRunning() && HB_Core.GetMeetingState() == 0
		meetQ.Stop()
	endif
	SetDateMode(0, None)
EndFunction

; ------------------------------------------------------------------ life together: follow me, live with me
Quest Function LifeQ()
	return Game.GetFormFromFile(0x900, "Herzensband.esp") as Quest
EndFunction

ObjectReference Function LifeMarker(int slot, int which)   ; 0 house, 1 bed, 2 kitchen
	return Game.GetFormFromFile(0x910 + slot * 4 + which, "Herzensband.esp") as ObjectReference
EndFunction

ReferenceAlias Function AliasOf(Actor npc, int fromId, int toId)
	Quest q = LifeQ()
	int i = fromId
	while q && i <= toId
		ReferenceAlias ra = q.GetAliasById(i) as ReferenceAlias
		if ra && ra.GetActorReference() == npc
			return ra
		endif
		i += 1
	endwhile
	return None
EndFunction

Function LifeFollow(Actor npc, bool on)
	Quest q = LifeQ()
	Faction fol = Game.GetFormFromFile(0x901, "Herzensband.esp") as Faction
	if !q
		HB_Core.TestReport("life: quest missing")
		return
	endif
	if !q.IsRunning()
		q.Start()
	endif
	ReferenceAlias mine = AliasOf(npc, 0, 3)
	if on && !mine
		int i = 0
		while i < 4 && !mine
			ReferenceAlias ra = q.GetAliasById(i) as ReferenceAlias
			if ra && !ra.GetReference()
				ra.ForceRefTo(npc)
				mine = ra
			endif
			i += 1
		endwhile
		if fol
			npc.AddToFaction(fol)
		endif
	elseif !on
		if mine
			mine.Clear()
		endif
		if fol
			npc.RemoveFromFaction(fol)
		endif
	endif
	npc.EvaluatePackage()
	HB_Core.TestReport("life: " + npc.GetDisplayName() + " follows " + on + " (alias " + (mine != None) + ")")
EndFunction

Function LifeApply(Actor npc, string act)
	int[] info = HB_Core.LifeInfo(npc)
	int slot = info[1]
	if act == "life_follow" || act == "life_movein"
		LifeFollow(npc, true)
		LifeSync(npc)   ; she lives with you: out of the house routine while she is out with you
	elseif act == "life_unfollow"
		LifeFollow(npc, false)
		LifeSync(npc)   ; she lives with you: straight back into the house routine
	elseif act == "life_relocate"
		; out of the old house's routine (any slot), she follows you through the tour of the new one
		ReferenceAlias old = AliasOf(npc, 10, 17)
		if old
			old.Clear()
		endif
		LifeFollow(npc, true)
		LifeMarker(slot, 0).MoveTo(player)
		HB_Core.TestReport("life: " + npc.GetDisplayName() + " moves house - house marker set, slot " + slot)
	elseif act == "life_home_here"
		LifeMarker(slot, 0).MoveTo(player)
		HB_Core.TestReport("life: house marker set, slot " + slot)
	elseif act == "life_home_bed" || act == "life_home_kitchen"
		int which = 1
		if act == "life_home_kitchen"
			which = 2
		endif
		; like My Home Is Your Home: the marker goes where YOU stand - free floor she can walk to. At the furniture's centre it sat
		; inside the bed's / hearth's collision, her packages walked to a point nobody can reach and Skyrim blocked her way.
		ObjectReference spot = HB_Core.LifeSpot(npc, which)
		LifeMarker(slot, which).MoveTo(player)
		HB_Core.TestReport("life: " + act + " marker at " + spot)
	elseif act == "life_home_done"
		; whatever you didn't show her, she found herself (bed and hearth nearest the door you came in by - or the house marker)
		ObjectReference bed = HB_Core.LifeSpot(npc, 1)
		ObjectReference hearth = HB_Core.LifeSpot(npc, 2)
		; she may sleep in your beds - like a vanilla spouse (player home beds belong to PlayerBedOwnership)
		Faction bedOwners = Game.GetForm(0x000F2073) as Faction
		if bedOwners
			npc.AddToFaction(bedOwners)
			player.AddToFaction(bedOwners)   ; your bed stays yours
			; a house mod's bed is often owned by you as a person: like a vanilla home it now belongs to the household (you and her)
			; your house, your bed - whoever the house mod made its owner, it now belongs to the household (you and her)
			if bed
				HB_Core.TestReport("life: bed " + bed + " was owned by " + bed.GetActorOwner() + " / " + bed.GetFactionOwner() + " - now the household's")
				bed.SetFactionOwner(bedOwners)
			endif
		endif
		; what you showed her stays where you stood; only what you didn't show her goes to the spot she found herself
		if LifeMarker(slot, 1).GetParentCell() != player.GetParentCell()
			if bed
				LifeMarker(slot, 1).MoveTo(bed)
			else
				LifeMarker(slot, 1).MoveTo(LifeMarker(slot, 0))
			endif
		endif
		if LifeMarker(slot, 2).GetParentCell() != player.GetParentCell()
			if hearth
				LifeMarker(slot, 2).MoveTo(hearth)
			else
				LifeMarker(slot, 2).MoveTo(LifeMarker(slot, 0))
			endif
		endif
		LifeJob(slot, info[4])
		LifeFollow(npc, false)
		ReferenceAlias ra = LifeQ().GetAliasById(10 + slot) as ReferenceAlias
		if ra
			ra.ForceRefTo(npc)
		endif
		npc.EvaluatePackage()
		HB_Core.TestReport("life: " + npc.GetDisplayName() + " lives here now, slot " + slot + ", bed " + bed + ", hearth " + hearth + ", job " + info[4])
	elseif act == "life_job"
		LifeJob(slot, info[4])
		npc.EvaluatePackage()
	elseif StringUtil.Find(act, "life_work:") == 0 || act == "life_quitwork"
		LifeJob(slot, 0)
		LifeWork(npc, HB_Core.AtWork(npc))
	elseif act == "life_moveout"
		ReferenceAlias ra = AliasOf(npc, 10, 17)
		if ra
			ra.Clear()
		endif
		Faction bedOwners = Game.GetForm(0x000F2073) as Faction
		Faction married = Game.GetForm(0x000C6472) as Faction
		if bedOwners && !(married && npc.IsInFaction(married))
			npc.RemoveFromFaction(bedOwners)
		endif
		LifeFollow(npc, false)
	endif
EndFunction

Function LifeJob(int slot, int keeps)
	GlobalVariable g = Game.GetFormFromFile(0x910 + slot * 4 + 3, "Herzensband.esp") as GlobalVariable
	if g
		g.SetValue(keeps)
	endif
EndFunction

; her shift: the workplace's own package on top, the person she replaces steps aside
Function LifeWork(Actor npc, bool on)
	if !npc
		return
	endif
	Package work = HB_Core.WorkPackage(npc)
	Actor other = HB_Core.WorkReplaces(npc)
	if on && work
		ActorUtil.AddPackageOverride(npc, work, 100)
		if other && other != npc && !other.IsDisabled()
			other.DisableNoWait()
		endif
	else
		if work
			ActorUtil.RemovePackageOverride(npc, work)
		endif
		if other && other.IsDisabled()
			other.EnableNoWait()
		endif
		; far away and not loaded: she simply is home - nobody sees her walk across Skyrim
		int[] info = HB_Core.LifeInfo(npc)
		if !on && info[0] == 3 && !npc.Is3DLoaded() && info[1] >= 0
			npc.MoveTo(LifeMarker(info[1], 0))
		endif
	endif
	npc.EvaluatePackage()
	HB_Core.TestReport("life: " + npc.GetDisplayName() + " work " + on + " package " + work)
EndFunction

; the safety net: whatever got in the way, put her AI back the way Heartbound says it should be
Function LifeSync(Actor npc)
	if !npc || OActor.IsInOStim(npc) || npc.IsInDialogueWithPlayer()
		return   ; not now - the next check comes in 20 seconds
	endif
	Quest q = LifeQ()
	if !q
		return
	endif
	if !q.IsRunning()
		q.Start()
	endif
	int[] info = HB_Core.LifeInfo(npc)
	int lstate = info[0]
	int slot = info[1]
	bool changed = false
	bool outWithYou = info.Length > 6 && info[6] == 1   ; she lives with you and is out with you now
	bool wantFollow = lstate == 1 || (lstate == 2) || (lstate == 3 && outWithYou)
	ReferenceAlias fol = AliasOf(npc, 0, 3)
	if wantFollow && !fol
		LifeFollow(npc, true)
		changed = true
	elseif !wantFollow && fol
		LifeFollow(npc, false)
		changed = true
	endif
	ReferenceAlias res = AliasOf(npc, 10, 17)
	if lstate == 3 && slot >= 0 && !outWithYou
		ReferenceAlias want = q.GetAliasById(10 + slot) as ReferenceAlias
		if res != want
			if res
				res.Clear()
			endif
			want.ForceRefTo(npc)
			changed = true
		endif
		Faction bedOwners = Game.GetForm(0x000F2073) as Faction
		if bedOwners && !npc.IsInFaction(bedOwners)
			npc.AddToFaction(bedOwners)
		endif
		LifeJob(slot, info[4])
		; her work package: on exactly during her hours
		Package work = HB_Core.WorkPackage(npc)
		if work
			if HB_Core.AtWork(npc)
				ActorUtil.AddPackageOverride(npc, work, 100)
			else
				ActorUtil.RemovePackageOverride(npc, work)
			endif
		endif
	elseif res
		res.Clear()
		changed = true
	endif
	npc.EvaluatePackage()
	if changed
		HB_Core.TestReport("life sync: " + npc.GetDisplayName() + " repaired (lstate " + lstate + ", slot " + slot + ")")
	endif
EndFunction
