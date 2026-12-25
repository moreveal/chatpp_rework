#pragma once

#include <windows.h>
#include <commctrl.h>

#pragma comment(lib, "Comctl32.lib")

// One registration per game window. Other subclasses can attach before or after us.
class ChatWindow final
{
public:
    explicit ChatWindow(SUBCLASSPROC callback) : callback_(callback) {}

    bool attach(HWND window)
    {
        if (!window || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId())
            return false;
        if (window == window_) return true;
        if (!SetWindowSubclass(window, callback_, id(), 0)) return false;
        detach(window_);
        window_ = window;
        return true;
    }

    void detach(HWND window)
    {
        if (!window || window != window_) return;
        RemoveWindowSubclass(window, callback_, id());
        window_ = nullptr;
    }

private:
    UINT_PTR id() const { return reinterpret_cast<UINT_PTR>(this); }
    SUBCLASSPROC callback_;
    HWND window_ = nullptr;
};
