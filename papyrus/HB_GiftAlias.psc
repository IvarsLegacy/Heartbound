Scriptname HB_GiftAlias extends ReferenceAlias
{Herzensband - counts what the player hands over in the gift menu}

Event OnItemAdded(Form akBaseItem, int aiItemCount, ObjectReference akItemReference, ObjectReference akSourceContainer)
	if akSourceContainer == Game.GetPlayer()
		HB_Core.GiftItem(GetActorReference(), akBaseItem, aiItemCount)
	endif
EndEvent
