#pragma once

#include <windows.h>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <vector>

enum SAMPAddressesType {
	// Addresses
    SAMP_ADDRESS_CHAT_RENDER,
    SAMP_ADDRESS_CHAT_RENDER_ENTRY,
    SAMP_ADDRESS_CHAT_ADD_ENTRY,
    SAMP_ADDRESS_CHAT_GET_FONTFACE,
    SAMP_ADDRESS_COMMAND_SET_PAGESIZE,
    SAMP_ADDRESS_COMMAND_SET_PAGESIZE_HINT,
    SAMP_ADDRESS_GLOBAL_GAME_PTR,
    SAMP_ADDRESS_FONTSIZE_VALUE,
    SAMP_ADDRESS_RECALC_FONTSIZE,
    SAMP_ADDRESS_GAME_SET_CURSOR_MODE,
    SAMP_ADDRESS_CHAT_DRAW,
    SAMP_ADDRESS_INPUT_OPEN,
    SAMP_ADDRESS_GAME_MENU_VISIBLE,
    // Offsets
    SAMP_OFFSET_GLOBAL_GAME_MOUSEMODE,
    // Counter
    SAMP_ADDRESS_AMOUNT
};

namespace {
std::array<uintptr_t, SAMP_ADDRESS_AMOUNT> sampAddresses{};

uintptr_t findUniquePattern(HMODULE module, const char* pattern, bool executable)
{
	if (!module) return 0;
	std::vector<int> bytes;
	std::istringstream stream(pattern);
	std::string token;
	while (stream >> token)
		bytes.push_back(token == "??" ? -1 : static_cast<int>(std::strtoul(token.c_str(), nullptr, 16)));
	if (bytes.empty()) return 0;

	const auto* base = reinterpret_cast<const uint8_t*>(module);
	const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
	if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
	const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
	if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;

	uintptr_t match = 0;
	const auto* section = IMAGE_FIRST_SECTION(nt);
	for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section)
	{
		if (!(section->Characteristics & IMAGE_SCN_MEM_READ) ||
			(executable && !(section->Characteristics & IMAGE_SCN_MEM_EXECUTE))) continue;
		const size_t length = section->Misc.VirtualSize;
		if (length < bytes.size()) continue;
		const auto* start = base + section->VirtualAddress;
		for (size_t pos = 0; pos <= length - bytes.size(); ++pos)
		{
			size_t j = 0;
			for (; j < bytes.size(); ++j)
				if (bytes[j] >= 0 && start[pos + j] != bytes[j]) break;
			if (j != bytes.size()) continue;
			if (match) return 0; // Ambiguous signatures must never install a hook.
			match = reinterpret_cast<uintptr_t>(start + pos);
		}
	}
	return match;
}

// The stock first instruction and a chained x86 near jump are both five
// bytes. Match the unchanged suffix once and reject unknown entry forms.
// This optional lookup must never gate initialization of chat rendering.
uintptr_t findChatWindowProc(HMODULE module)
{
	const auto entry = findUniquePattern(module, "?? ?? ?? ?? ?? 83 EC 10 83 F8 0A", true);
	if (!entry) return 0;
	const auto first = *reinterpret_cast<const uint8_t*>(entry);
	return first == 0xA1 || first == 0xE9 ? entry : 0;
}

uintptr_t SAMPGetAddress(SAMPAddressesType type) { return sampAddresses[type]; }
uintptr_t SAMPGetOffset(SAMPAddressesType type) { return sampAddresses[type]; }

bool resolveSampSymbols(HMODULE module)
{
	if (!module) return false;
	struct Signature { SAMPAddressesType type; const char* pattern; bool code; };
	static constexpr Signature signatures[] = {
		{ SAMP_ADDRESS_CHAT_RENDER, "55 8B EC 83 E4 F8 83 EC 70", true },
		{ SAMP_ADDRESS_CHAT_RENDER_ENTRY, "55 8B EC 83 E4 F8 81 EC 0C 02 00 00", true },
		{ SAMP_ADDRESS_CHAT_ADD_ENTRY, "55 56 8B E9 57 8D BD ?? ?? ?? ?? 8D B5 ?? ?? ?? ?? B9 9C 18 00 00", true },
		{ SAMP_ADDRESS_CHAT_GET_FONTFACE, "8B 0D ?? ?? ?? ?? 85 C9 74 1F 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 74 11", true },
		{ SAMP_ADDRESS_COMMAND_SET_PAGESIZE, "51 56 8B 74 24 ?? 8B C6 8D 50 ?? EB ?? 8D 49 ?? 8A 08 40 84 C9 75 ?? 2B C2 89 44 24 ?? 74 ?? 56 E8 ?? ?? ?? ?? 8B F0 83 C4 04 83 FE 0A", true },
		{ SAMP_ADDRESS_COMMAND_SET_PAGESIZE_HINT, "70 61 67 65 73 69 7A 65 20 5B 31 30 2D 32 30 5D 20 28 6C 69 6E 65 73 29", false },
		{ SAMP_ADDRESS_FONTSIZE_VALUE, "A1 ?? ?? ?? ?? 3D 00 04 00 00", true },
		{ SAMP_ADDRESS_RECALC_FONTSIZE, "83 EC 10 56 68 00 00 00 FF", true },
		{ SAMP_ADDRESS_GAME_SET_CURSOR_MODE, "55 8B EC 8B 45 ?? 83 F8 02", true },
		{ SAMP_ADDRESS_CHAT_DRAW, "56 8B F1 8B 86 ?? ?? ?? ?? 85 C0 0F 84 ?? ?? ?? ?? 8B 4E", true },
		{ SAMP_ADDRESS_INPUT_OPEN, "83 EC 10 56 8B F1 8B 86", true },
		{ SAMP_ADDRESS_GAME_MENU_VISIBLE, "8B 0D ?? ?? ?? ?? 33 C0 85 C9 0F 95 C0", true }
	};
	std::array<uintptr_t, SAMP_ADDRESS_AMOUNT> resolved{};
	for (const auto& sig : signatures)
	{
		resolved[sig.type] = findUniquePattern(module, sig.pattern, sig.code);
		if (!resolved[sig.type]) return false;
	}
	const auto gameReference = findUniquePattern(module,
		"8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 74 ?? C7 86 D6 63 00 00 00 00 00 00", true);
	if (!gameReference) return false;
	resolved[SAMP_ADDRESS_GLOBAL_GAME_PTR] = *reinterpret_cast<const uint32_t*>(gameReference + 2);
	const auto cursorModeWrite = findUniquePattern(module,
		"C7 46 ?? 02 00 00 00 5F 5E 5D C2 08 00", true);
	if (!cursorModeWrite) return false;
	resolved[SAMP_OFFSET_GLOBAL_GAME_MOUSEMODE] = *reinterpret_cast<const uint8_t*>(cursorModeWrite + 2);
	if (resolved[SAMP_OFFSET_GLOBAL_GAME_MOUSEMODE] == 0) return false;
	sampAddresses = resolved;
	return true;
}

}
