// Exercise the bundled x86 kthook against a local test window procedure.
#include "../pch.h"
#include <cassert>
#include <cstdio>

#ifdef NDEBUG
#error Run the window test with assertions enabled
#endif

using WindowHook = kthook::kthook_simple<WNDPROC>;
static int calls;
static bool editing;

__declspec(noinline) static LRESULT CALLBACK original(HWND, UINT, WPARAM key, LPARAM)
{
    calls = calls * 10 + 3;
    return key;
}

static LRESULT CALLBACK peer(const WindowHook& hook, HWND window, UINT msg, WPARAM key, LPARAM flags)
{
    calls = calls * 10 + 2;
    return hook.call_trampoline(window, msg, key, flags);
}

static LRESULT CALLBACK editor(const WindowHook& hook, HWND window, UINT msg, WPARAM key, LPARAM flags)
{
    calls = calls * 10 + 1;
    if (editing && msg == WM_KEYDOWN) return TRUE;
    return hook.call_trampoline(window, msg, key, flags);
}

int main()
{
    WNDPROC volatile target = original;
    WindowHook first, second;
    first.set_dest(target);
    first.set_cb(peer);
    assert(first.install());
    assert(*reinterpret_cast<const unsigned char*>(target) == 0xE9);
    second.set_dest(target);
    second.set_cb(editor);
    assert(second.install());
    assert(target(nullptr, WM_KEYDOWN, VK_RETURN, 0) == VK_RETURN && calls == 123);
    editing = true;
    calls = 0;
    assert(target(nullptr, WM_KEYDOWN, VK_ESCAPE, 0) == TRUE && calls == 1);
    calls = 0;
    assert(target(nullptr, WM_MOUSEMOVE, 7, 0) == 7 && calls == 123);
    assert(second.remove());
    calls = 0;
    assert(target(nullptr, WM_KEYDOWN, VK_ESCAPE, 0) == VK_ESCAPE && calls == 23);
    assert(first.remove());
    puts("Chained window hooks, editor isolation, forwarding and peer restoration passed");
}
