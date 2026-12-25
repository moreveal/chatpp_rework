#pragma once

#include <windows.h>
#include <array>
#include <mutex>

// Only the game window owns these messages. Its message pump may run on
// another thread, so all editor and ImGui work happens during Present.
class EditorInput final
{
    struct Event { UINT msg; WPARAM key; LPARAM flags; };
    static inline std::mutex guard;
    static inline std::array<Event, 256> events{};
    static inline size_t count = 0;
    static inline HWND target = nullptr;
    static inline HHOOK hook = nullptr;

public:
    // Internal event only. WH_GETMESSAGE installed with SetWindowsHookExW
    // receives UTF-16 even for an ANSI window using PeekMessageA.
    static constexpr UINT Utf16 = WM_APP + 1;
    static bool start(HWND window)
    {
        DWORD process = 0;
        const DWORD owner = GetWindowThreadProcessId(window, &process);
        if (!owner || process != GetCurrentProcessId()) return false;
        {
            std::lock_guard lock(guard);
            if (hook && target == window) return true;
        }
        stop();
        std::lock_guard lock(guard);
        hook = SetWindowsHookExW(WH_GETMESSAGE, route, nullptr, owner);
        if (hook) target = window;
        return hook != nullptr;
    }

    static void stop()
    {
        HHOOK previous;
        {
            std::lock_guard lock(guard);
            previous = hook;
            hook = nullptr;
            target = nullptr;
            count = 0;
        }
        if (previous) UnhookWindowsHookEx(previous);
    }

    static bool accept(HWND window, UINT msg, WPARAM key, LPARAM flags, bool unicodeQueue = false)
    {
        if (msg != WM_KEYDOWN && msg != WM_KEYUP && msg != WM_CHAR && msg != WM_DEADCHAR)
            return false;
        std::lock_guard lock(guard);
        if (!target || window != target) return false;
        // Never leak a key into gameplay if the renderer stalls. Keep the
        // latest release event so that the editor can still close.
        if (msg == WM_CHAR && unicodeQueue) msg = Utf16;
        if (count < events.size()) events[count++] = {msg, key, flags};
        else if (msg == WM_KEYUP) events.back() = {msg, key, flags};
        return true;
    }

    template<class Receive>
    static size_t drain(Receive receive)
    {
        std::array<Event, 256> batch;
        size_t size;
        HWND window;
        {
            std::lock_guard lock(guard);
            size = count;
            if (!size) return 0;
            window = target;
            for (size_t i = 0; i < size; ++i) batch[i] = events[i];
            count = 0;
        }
        for (size_t i = 0; i < size; ++i)
        {
            const auto& e = batch[i];
            receive(window, e.msg, e.key, e.flags);
        }
        return size;
    }

private:
    static LRESULT CALLBACK route(int code, WPARAM action, LPARAM data)
    {
        if (code == HC_ACTION && (action & PM_REMOVE))
        {
            auto& msg = *reinterpret_cast<MSG*>(data);
            if (accept(msg.hwnd, msg.message, msg.wParam, msg.lParam, true))
            {
                if (msg.message == WM_KEYDOWN && msg.wParam != VK_RETURN && msg.wParam != VK_ESCAPE)
                    TranslateMessage(&msg);
                msg.message = WM_NULL;
                msg.wParam = 0;
                msg.lParam = 0;
            }
        }
        return CallNextHookEx(nullptr, code, action, data);
    }
};
