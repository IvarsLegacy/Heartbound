Scriptname HB_PlayerAlias extends ReferenceAlias
{Herzensband - re-registers events after loading a save}

Event OnPlayerLoadGame()
	(GetOwningQuest() as HB_Main).Init()
EndEvent
