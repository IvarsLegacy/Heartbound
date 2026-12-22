Scriptname HB_MCM extends SKI_ConfigBase
{Heartbound's page in the Mod Configuration Menu: the keys that open Heartbound. Everything else lives in Heartbound's own menu.}

int keyOpt
int padOpt
int padHoldOpt

Event OnConfigInit()
	ModName = "Heartbound"
EndEvent

Event OnPageReset(string page)
	SetCursorFillMode(TOP_TO_BOTTOM)
	AddHeaderOption("Open Heartbound")
	keyOpt = AddKeyMapOption("Key", KeyNow(), OPTION_FLAG_WITH_UNMAP)
	padOpt = AddKeyMapOption("Controller button (hold)", PadNow(), OPTION_FLAG_WITH_UNMAP)
	padHoldOpt = AddSliderOption("Hold time", HB_Core.GetSetting("padHold") / 10.0, "{1} s")
	AddEmptyOption()
	AddTextOption("All other settings:", "")
	AddTextOption("Heartbound menu > Settings", "")
EndEvent

; the key now in use: a free key set here, or the one picked in Heartbound's own list
int Function KeyNow()
	int k = HB_Core.GetSetting("keyCode")
	if k > 0
		return k
	endif
	int[] codes = new int[12]
	codes[1] = 35
	codes[2] = 36
	codes[3] = 37
	codes[4] = 38
	codes[5] = 49
	codes[6] = 48
	codes[7] = 34
	codes[8] = 22
	codes[9] = 24
	codes[10] = 25
	codes[11] = 65
	int i = HB_Core.GetSetting("hotkey")
	if i > 0 && i < 12
		return codes[i]
	endif
	return -1
EndFunction

int Function PadNow()
	int k = HB_Core.GetSetting("padCode")
	if k > 0
		return k
	endif
	int i = HB_Core.GetSetting("padButton")
	if i == 1
		return 267   ; D-pad down
	elseif i == 2
		return 266   ; D-pad up
	elseif i == 3
		return 272   ; left stick
	elseif i == 4
		return 273   ; right stick
	elseif i == 5
		return 271   ; Back
	endif
	return -1
EndFunction

Event OnOptionKeyMapChange(int option, int keyCode, string conflictControl, string conflictName)
	if conflictControl != ""
		string owner = "Skyrim"
		if conflictName != ""
			owner = conflictName
		endif
		if !ShowMessage("This key is already used for \"" + conflictControl + "\" (" + owner + ").\nUse it for Heartbound anyway?", true, "Yes", "No")
			return
		endif
	endif
	if keyCode < 0
		keyCode = 0
	endif
	if option == keyOpt
		HB_Core.SetSetting("keyCode", keyCode)
		HB_Core.SetSetting("hotkey", 0)   ; the free key replaces the list choice
		SetKeyMapOptionValue(keyOpt, KeyNow())
	elseif option == padOpt
		HB_Core.SetSetting("padCode", keyCode)
		HB_Core.SetSetting("padButton", 0)
		SetKeyMapOptionValue(padOpt, PadNow())
	endif
EndEvent

Event OnOptionSliderOpen(int option)
	if option == padHoldOpt
		SetSliderDialogStartValue(HB_Core.GetSetting("padHold") / 10.0)
		SetSliderDialogDefaultValue(0.6)
		SetSliderDialogRange(0.3, 1.5)
		SetSliderDialogInterval(0.1)
	endif
EndEvent

Event OnOptionSliderAccept(int option, float value)
	if option == padHoldOpt
		HB_Core.SetSetting("padHold", Math.Floor(value * 10.0 + 0.5))
		SetSliderOptionValue(padHoldOpt, value, "{1} s")
	endif
EndEvent

Event OnOptionHighlight(int option)
	if option == keyOpt
		SetInfoText("Press opens Heartbound: looking at someone opens their page, otherwise the main menu. Any key works - also one your Steam controller layout sends (e.g. a long D-pad press mapped to 2).")
	elseif option == padOpt
		SetInfoText("Hold this controller button to open Heartbound. A short press still goes to the game.")
	elseif option == padHoldOpt
		SetInfoText("How long the controller button must be held.")
	endif
EndEvent
