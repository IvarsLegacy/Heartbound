// (1.2) Overlays: windows that other mods draw inside Skyrim (Open Animation Replacer's editor, ImGui menus ...) are no Skyrim menus,
// so UI::IsMenuOpen never sees them. While one is open Heartbound keeps still.
#include "HB.h"
#include <Windows.h>

namespace HB::AI
{
	namespace
	{
		bool SkyrimInFront()
		{
			DWORD pid = 0;
			if (HWND fg = ::GetForegroundWindow()) ::GetWindowThreadProcessId(fg, &pid);
			return pid == ::GetCurrentProcessId();
		}
	}

	bool OverlayOpen()
	{
		// overlay windows (OBody NG, OAR's editor, other ImGui menus) freeze the game and take the keyboard while they are open (tested 23.12.)
		if (auto m = RE::Main::GetSingleton(); m && m->GetRuntimeData().freezeTime) return true;
		if (auto cm = RE::ControlMap::GetSingleton(); cm && cm->GetRuntimeData().textEntryCount > 0) return true;
		if (!SkyrimInFront()) return false;   // the pointer belongs to another program then
		CURSORINFO ci{ sizeof(CURSORINFO) };
		return ::GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING) && ci.hCursor;
	}

	std::string OverlayReport()
	{
		// (test) everything about input and menus, to see what an overlay window changes
		std::string extra;
		if (auto ui = RE::UI::GetSingleton()) {
			std::string open;
			for (auto& [name, entry] : ui->menuMap)
				if (ui->IsMenuOpen(name)) open += std::string(name.c_str()) + ",";
			extra += std::format("menus [{}] stack {} pauses {} modal {} cursorKeep {} ", open, ui->menuStack.size(), ui->numPausesGame, ui->modal, ui->numDontHideCursorWhenTopmost);
		}
		if (auto cm = RE::ControlMap::GetSingleton()) {
			auto& rd = cm->GetRuntimeData();
			std::string ctx;
			for (auto c : rd.contextPriorityStack) ctx += std::to_string(static_cast<int>(c)) + ",";
			extra += std::format("ctx [{}] controls {:X} textEntry {} ignoreKbm {} ", ctx, rd.enabledControls.underlying(), rd.textEntryCount, rd.ignoreKeyboardMouse);
		}
		if (auto m = RE::Main::GetSingleton()) extra += std::format("freeze {} ", m->GetRuntimeData().freezeTime);
		POINT pt{}; ::GetCursorPos(&pt);
		extra += std::format("mouse {},{} ", pt.x, pt.y);
		CURSORINFO ci{ sizeof(CURSORINFO) };
		const bool ok = ::GetCursorInfo(&ci);
		return extra + std::format("front {} cursor {} showing {} overlay {}", SkyrimInFront(), ok && ci.hCursor ? "yes" : "no",
			ok && (ci.flags & CURSOR_SHOWING), OverlayOpen());
	}
}
