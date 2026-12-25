// Build from an x86 MSVC developer prompt. No game code is executed.
#include "../ChatWindow.h"
#include "../ChatEntryManager.h"
#include "../SampSymbols.h"
#include <cstdio>
#ifdef NDEBUG
#error Run the compatibility test with assertions enabled
#endif
#include <cassert>

static int seen[3];
static LRESULT CALLBACK observe(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
static ChatWindow chat(observe);

static LRESULT CALLBACK observe(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR)
{
    if (msg == WM_NCDESTROY) chat.detach(hwnd);
    if (msg == WM_MOUSEMOVE || msg == WM_RBUTTONDOWN) ++seen[0];
    return DefSubclassProc(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK peer(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR)
{
    if (msg == WM_MOUSEMOVE || msg == WM_RBUTTONDOWN) ++seen[1];
    return DefSubclassProc(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK game(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_MOUSEMOVE || msg == WM_RBUTTONDOWN) return ++seen[2];
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static int STDMETHODCALLTYPE measure(void*, void*, const char*, int, RECT* bounds, DWORD flags, D3DCOLOR)
{
    assert(flags & DT_CALCRECT);
    bounds->right = 680;
    return 19;
}

static void testRows()
{
    ChatEntryManager rows;
    CChat chat{};
    CScrollBar scroll{};
    chat.m_pScrollbar = &scroll;
    scroll.m_nPos = 90;
    chat.m_nPageSize = 10;
    chat.m_nCharHeight = 19;
    auto& first = chat.m_entry[90];
    auto& second = chat.m_entry[91];
    strcpy_s(first.m_szText, "Connected. Joining the game...");
    strcpy_s(second.m_szText, "Message");
    strcpy_s(second.m_szPrefix, "Player");
    rows.observeDraw(chat, first.m_szText, {137, 10, 0, 0}, 11, 39);
    rows.observeDraw(chat, second.m_szPrefix, {137, 30, -1, -1}, 11, 39);
    rows.observeDraw(chat, second.m_szText, {205, 30, 0, 0}, 11, 39);
    assert(rows.getEntryIdByScreenCoords(56, 49) == 90);
    assert(rows.getEntryIdByScreenCoords(410, 68) == 90);
    assert(rows.getEntryIdByScreenCoords(410, 69) == 91);
    assert(rows.getEntryIdByScreenCoords(410, 89) == -1);
    assert(rows.getEntryIdByScreenCoords(55, 60) == -1);
    rows.translate(-90, -50);
    assert(rows.getEntryIdByScreenCoords(10, 0) == 90);
    rows.clear();
    assert(rows.getEntryIdByScreenCoords(10, 0) == -1);

    void* methods[15]{};
    methods[14] = reinterpret_cast<void*>(&measure);
    CFont font{methods};
    CFonts fonts{&font};
    chat.m_pFontRenderer = &fonts;
    chat.m_entry[99] = second;
    rows.observeDraw(chat, "Message", {140, 190, 0, 0}, 0, 0);
    assert(rows.getEntryIdByScreenCoords(819, 191) == 99);
    assert(rows.getEntryIdByScreenCoords(820, 191) == -1);
    rows.observeDraw(chat, "Message", {140, 50, 0, 0}, 0, 0);
    assert(rows.getEntryIdByScreenCoords(140, 51) == -1);
    rows.observeDraw(chat, "Connected. Joining the game...", {140, 10, 0, 0}, 0, 0);
    assert(rows.getEntryIdByScreenCoords(140, 12) == 90);
    puts("Row geometry, copies, duplicate messages and offsets passed");
}

int wmain(int argc, wchar_t** argv)
{
    testRows();
    WNDCLASSW wc{};
    wc.lpfnWndProc = game;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"ChatWindowTest";
    assert(RegisterClassW(&wc));
    for (bool first : {true, false})
    {
        HWND hwnd = CreateWindowW(wc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
        assert(hwnd);
        if (first) assert(chat.attach(hwnd));
        assert(SetWindowSubclass(hwnd, peer, 1, 0));
        assert(chat.attach(hwnd));
        assert(chat.attach(hwnd));
        seen[0] = seen[1] = seen[2] = 0;
        assert(SendMessageW(hwnd, WM_MOUSEMOVE, 0, 0) == 1);
        assert(SendMessageW(hwnd, WM_RBUTTONDOWN, 0, 0) == 2);
        assert(seen[0] == 2 && seen[1] == 2 && seen[2] == 2);
        assert(DestroyWindow(hwnd));
    }
    puts("Window chain passed in both orders");
    for (int i = 1; i < argc; ++i)
    {
        HANDLE file = CreateFileW(argv[i], GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        assert(file != INVALID_HANDLE_VALUE);
        HANDLE image = CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, nullptr);
        assert(image);
        auto module = static_cast<HMODULE>(MapViewOfFile(image, FILE_MAP_READ, 0, 0, 0));
        assert(module && resolveSampSymbols(module));
        const auto stock = findUniquePattern(module, "A1 ?? ?? ?? ?? 83 EC 10 83 F8 0A", true);
        assert(stock && findChatWindowProc(module) == stock);
        assert(UnmapViewOfFile(module));
        CloseHandle(image);
        CloseHandle(file);
        printf("Resolved %ls\n", argv[i]);
    }
}
