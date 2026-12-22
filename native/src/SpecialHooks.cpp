// Hooks for special characters with a story of their own. In this build they do nothing.
#include "HB.h"

namespace HB
{
	bool IsSpecial(RE::Actor*) { return false; }
	void SpecialSync(RE::Actor*, Rel&) {}
	void SpecialBreakup(RE::Actor*) {}
	void SpecialSpells(RE::Actor*) {}
	void SpecialStaffFix() {}
	void SpecialTick(double) {}
	void SpecialDebug(const std::string&) {}
	bool SpecialPrompt(RE::Actor*, const std::string&, std::string&, std::string&, std::string&, std::string&, std::string&) { return false; }
	void SpecialAnswer(RE::Actor*, Rel&, const std::string&, const std::string&) {}
}
