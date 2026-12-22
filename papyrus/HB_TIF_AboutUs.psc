;BEGIN FRAGMENT CODE - Do not edit anything between this and the end comment
;NEXT FRAGMENT INDEX 1
Scriptname HB_TIF_AboutUs Extends TopicInfo Hidden

;BEGIN FRAGMENT Fragment_0
Function Fragment_0(ObjectReference akSpeakerRef)
Actor akSpeaker = akSpeakerRef as Actor
;BEGIN CODE
; "About us..." in normal dialogue: the conversation closes and Heartbound opens this person's page
int n = 0
while UI.IsMenuOpen("Dialogue Menu") && n < 30
	Utility.Wait(0.1)
	n += 1
endwhile
Utility.Wait(0.2)
HB_Core.OpenPerson(akSpeaker)
;END CODE
EndFunction
;END FRAGMENT

;END FRAGMENT CODE - Do not edit anything between this and the begin comment
