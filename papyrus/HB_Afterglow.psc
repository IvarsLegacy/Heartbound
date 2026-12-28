Scriptname HB_Afterglow Hidden
{(1.2.7) Optional link to OStim Afterglow & Desires (OStimAfterglow.esp, Nexus 196178).
Heartbound's milestones that Afterglow cannot see itself count there too: a new partner, an engagement,
a private wedding, a reconciliation, a dinner, a night together, a gift that touched someone, the bath
after a scene. Afterglow keeps its own daily limit (the flag bits share it with Afterglow's own moments),
so nothing piles up. OStim scenes and witnesses are never passed on: Afterglow sees those itself.
Only called when OStimAfterglow.esp is loaded; compiled against Afterglow's sources, none of them shipped.}

Function Milestone(Actor npc, string kind) Global
	if !npc || Game.GetModByName("OStimAfterglow.esp") == 255
		return
	endif
	OStimAfterglowQuestScript ag = Game.GetFormFromFile(0x800, "OStimAfterglow.esp") as OStimAfterglowQuestScript
	if !ag
		return
	endif
	string n = npc.GetDisplayName()
	int got = 0
	if kind == "partner"
		got = ag.GainAffection(npc, 30, 64, "you became partners")
		ag.LogFirst("You and " + n + " became partners.", npc)
	elseif kind == "engaged"
		got = ag.GainAffection(npc, 30, 64, "your engagement")
		ag.LogFirst("You and " + n + " got engaged.", npc)
	elseif kind == "married"
		got = ag.GainAffection(npc, 30, 64, "your vows")
		ag.LogFirst("You and " + n + " exchanged vows in a quiet ceremony.", npc)
	elseif kind == "reconciled"
		ag.RestoreAffection(npc, 50)
		ag.LogMoment("You and " + n + " found your way back to each other.", npc)
	elseif kind == "dinner"
		got = ag.GainAffection(npc, 20, 32, "a dinner together")
	elseif kind == "night"
		got = ag.GainAffection(npc, 30, 8, "a night together")   ; flag 8 = Afterglow's own night: never twice a day
	elseif kind == "gift"
		got = ag.GainAffection(npc, 15, 16, "a gift")            ; flag 16 = Afterglow's own gift
	elseif kind == "bath"
		got = ag.GainAffection(npc, 10, 32, "the bath afterwards")
	endif
	HB_Core.TestReport("afterglow: " + kind + " with " + n + " -> +" + got + " affection there")
EndFunction
