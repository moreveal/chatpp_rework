#include "ChatEntryManager.h"
#include <cstring>
#include <algorithm>

#undef min
#undef max

ChatEntryManager::ChatEntryManager()
{
	entries.reserve(MAX_PAGESIZE);
}

namespace {
int renderedSlot(const CChat& chat, const char* text, long top)
{
    const auto offset = reinterpret_cast<uintptr_t>(text) - reinterpret_cast<uintptr_t>(chat.m_entry);
    if (offset < sizeof(chat.m_entry))
    {
        const auto field = offset % sizeof(CChatEntry);
        if (field != offsetof(CChatEntry, m_szPrefix) && field != offsetof(CChatEntry, m_szText))
            return -1;
        return static_cast<int>(offset / sizeof(CChatEntry));
    }

    // Some renderers pass a temporary copy. Resolve duplicates only if the
    // scrollbar and the vertical position identify a matching visible row.
    const auto length = strnlen_s(text, 144);
    if (!length || length >= 144) return -1;
    int expected = -1;
    if (chat.m_pScrollbar && chat.m_nPageSize > 0 && chat.m_nPageSize <= MAX_PAGESIZE)
    {
        const auto first = chat.m_pScrollbar->m_nPos;
        const int pitch = chat.m_nCharHeight + 1;
        if (first <= 100u - chat.m_nPageSize && top >= 10 && (top - 10) % pitch == 0 &&
            (top - 10) / pitch < chat.m_nPageSize)
            expected = static_cast<int>(first) + (top - 10) / pitch;
    }
    int match = -1;
    for (int i = 0; i < 100; ++i)
    {
        const auto& row = chat.m_entry[i];
        if (memcmp(row.m_szText, text, length + 1) != 0 &&
            (length >= sizeof(row.m_szPrefix) || memcmp(row.m_szPrefix, text, length + 1) != 0)) continue;
        if (i == expected) return i;
        match = match == -1 ? i : -2;
    }
    return match;
}

long textWidth(const CChat& chat, const char* text)
{
    auto font = chat.m_pFontRenderer ? chat.m_pFontRenderer->m_pFont : nullptr;
    if (!font || !font->m_lpVtbl) return 0;
    using DrawTextAProc = int(STDMETHODCALLTYPE*)(void*, void*, const char*, int, RECT*, DWORD, D3DCOLOR);
    auto draw = reinterpret_cast<DrawTextAProc>(font->m_lpVtbl[14]);
    RECT bounds{};
    if (draw) draw(font, nullptr, text, static_cast<int>(strnlen_s(text, 144)), &bounds,
                   DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX, 0);
    return bounds.right - bounds.left;
}
}

void ChatEntryManager::observeDraw(const CChat& chat, const char* text, CRect rect, int dx, int dy)
{
    if (!text || !*text || chat.m_nCharHeight < 1 || chat.m_nCharHeight > 256) return;
    const int slot = renderedSlot(chat, text, rect.y1);
    if (slot < 0) return;

    // DT_NOCLIP uses only the origin. The right edge can be zero or a sentinel.
    // Keep the historical chat column clickable, including timestamps and prefixes.
    const long left = std::min(45L, rect.x1);
    const long right = std::max(left + 450, rect.x1 + textWidth(chat, text));
    observe(slot, {left + dx, rect.y1 + dy, right + dx, rect.y1 + dy + chat.m_nCharHeight + 1});
}

void ChatEntryManager::observe(int entryId, const CRect& rect)
{
	for (auto& entry : entries)
	{
		if (entry.entryId != entryId) continue;
		entry.rect.x1 = std::min(entry.rect.x1, rect.x1);
		entry.rect.y1 = std::min(entry.rect.y1, rect.y1);
		entry.rect.x2 = std::max(entry.rect.x2, rect.x2);
		entry.rect.y2 = std::max(entry.rect.y2, rect.y2);
		return;
	}
	entries.push_back({rect, entryId});
}

int ChatEntryManager::getEntryIdByScreenCoords(
	int xPos,
	int yPos
) const
{
	for (const auto& entry : entries)
	{
		if (xPos >= static_cast<int>(entry.rect.x1) &&
			xPos < static_cast<int>(entry.rect.x2) &&
			yPos >= static_cast<int>(entry.rect.y1) &&
			yPos < static_cast<int>(entry.rect.y2))
		{
			return entry.entryId;
		}
	}

	return -1;
}

ChatEntryPosition* ChatEntryManager::getByEntryId(int entryId)
{
	for (auto& entry : entries)
	{
		if (entry.entryId == entryId)
			return &entry;
	}
	return nullptr;
}

void ChatEntryManager::clear()
{
	entries.clear();
}

void ChatEntryManager::translate(int dx, int dy)
{
	for (auto& entry : entries)
	{
		entry.rect.x1 += dx;
		entry.rect.x2 += dx;
		entry.rect.y1 += dy;
		entry.rect.y2 += dy;
	}
}
