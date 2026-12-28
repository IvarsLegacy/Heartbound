Scriptname HB_SkyrimNet Hidden
; (1.2.7) Optional link to SkyrimNet (SkyrimNet.esp, AI dialogue for NPCs). Only called when SkyrimNet is loaded.
; - Decorator "hb_relationship": SkyrimNet's prompt (Heartbound's character_bio file in SKSE/Plugins/SkyrimNet/external/
; ivarslegacy.heartbound) learns how this person feels about the player - stage, feelings, personality.
; - Decorators "hb_can_kiss", "hb_can_hug", "hb_can_date": SkyrimNet's AI may only choose Heartbound's actions when
; Heartbound itself would allow them. The actions run HB_Main.SN_Kiss/SN_Hug/SN_Date: {his} own question to you.
; - Heartbound's milestones (partners, engaged, married, a night, a dinner ...) become SkyrimNet events, so the people
; remember them. Nothing of SkyrimNet is shipped; compiled against its MIT-licensed API script.

Function Register() Global
	SkyrimNetApi.RegisterDecorator("hb_relationship", "HB_SkyrimNet", "Relationship")
	SkyrimNetApi.RegisterDecorator("hb_can_kiss", "HB_SkyrimNet", "CanKiss")
	SkyrimNetApi.RegisterDecorator("hb_can_hug", "HB_SkyrimNet", "CanHug")
	SkyrimNetApi.RegisterDecorator("hb_can_date", "HB_SkyrimNet", "CanDate")
	HB_Core.TestReport("skyrimnet: decorators registered (SkyrimNet " + SkyrimNetApi.GetBuildVersion() + ")")
EndFunction

string Function Relationship(Actor akActor) Global
	return HB_Core.SkyrimNetJson(akActor)
EndFunction

string Function Ok(bool b) Global
	if b
		return "{\"ok\":true}"
	endif
	return "{\"ok\":false}"
EndFunction

string Function CanKiss(Actor akActor) Global
	return Ok(HB_Core.SkyrimNetCan(akActor, "kiss"))
EndFunction

string Function CanHug(Actor akActor) Global
	return Ok(HB_Core.SkyrimNetCan(akActor, "hug"))
EndFunction

string Function CanDate(Actor akActor) Global
	return Ok(HB_Core.SkyrimNetCan(akActor, "date_invite"))
EndFunction

; Heartbound milestone -> SkyrimNet event (the people remember it; no forced reaction - Heartbound says its own lines)
Function Milestone(Actor npc, string kind) Global
	if !npc
		return
	endif
	Actor p = Game.GetPlayer()
	string n = npc.GetDisplayName()
	string pn = p.GetDisplayName()
	string text = ""
	if kind == "partner"
		text = pn + " and " + n + " became a couple."
	elseif kind == "engaged"
		text = pn + " and " + n + " got engaged."
	elseif kind == "married"
		text = pn + " and " + n + " exchanged vows in a quiet ceremony."
	elseif kind == "reconciled"
		text = pn + " and " + n + " made up and are together again."
	elseif kind == "dinner"
		text = pn + " and " + n + " had dinner together."
	elseif kind == "night"
		text = n + " spent the night with " + pn + "."
	elseif kind == "gift"
		text = pn + " gave " + n + " a gift that " + n + " loved."
	elseif kind == "bath"
		text = n + " stayed with " + pn + " and bathed together afterwards."
	endif
	if text != ""
		SkyrimNetApi.RegisterEvent("heartbound_" + kind, text, p, npc)
		HB_Core.TestReport("skyrimnet: event " + kind + " - " + text)
	endif
EndFunction
