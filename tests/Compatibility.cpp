// Build from an x86 MSVC developer prompt. No game code is executed.
#include "../ChatWindow.h"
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

int wmain(int argc, wchar_t** argv)
{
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
        assert(UnmapViewOfFile(module));
        CloseHandle(image);
        CloseHandle(file);
        printf("Resolved %ls\n", argv[i]);
    }
}
