// Run the production menu against an in-memory chat and real Dear ImGui.
#include "../pch.h"
#include "../ChatEntryManager.h"
#include "../ChatEncoding.h"
#include <cassert>
#include <map>
#include <thread>
#include <future>
#include <string>

#ifdef NDEBUG
#error Run the menu test with assertions enabled
#endif

#define CHAT_H
struct Chat
{
    static Chat& getInstance() { static Chat c; return c; }
    CChat storage{};
    CChat* pChat = &storage;
    int mSelectedEntry = 99;
    int mode = 3;
    bool mDragging = false;
    ChatEntryManager rows;
    static ChatEntryManager& getChatEntryManager() { return getInstance().rows; }
    static bool isGTAMenuActive() { return false; }
    static int getSampCursorMode() { return getInstance().mode; }
    static void setSampCursorMode(int m) { getInstance().mode = m; }
    static bool isInputOpen() { return true; }
    static RECT getMoveHandleRect() { return {}; }
    static bool isMoveHandleHovered() { return false; }
    static void chatUpdate() {}
    static inline int deleted = -1;
    static inline bool cleared = false;
    static void sampDeleteChatLine(int id) { deleted = id; }
    static void sampDeleteChatLineAll() { cleared = true; }
    static std::string convertFromUTF8(const std::string& s) { return ChatEncoding::convertFromUTF8(s, 1251); }
    static std::string convertToUTF8(const std::string& s) { return ChatEncoding::convertToUTF8(s, 1251); }
    static HWND getGameHWND() { return nullptr; }
    static std::string getFontRelativePathByName(const std::string&) { return {}; }
    static const char* getSampFontName() { return ""; }
    static float getSampFontSize() { return 16; }
};
void ImGui_ImplDX9_InvalidateDeviceObjects() {}
bool ImGui_ImplDX9_CreateDeviceObjects() { return true; }
#include "../Menu.h"

static std::map<std::string, ImVec2> targets;
namespace ImGui {
#define TRACK_WIDGET(name) \
    template<class... Args> bool track##name(const char* label, Args... args) { \
        bool changed = name(label, args...); \
        ImVec2 p = GetItemRectMin(); \
        targets[label] = ImVec2(p.x + 8, p.y + 8); \
        return changed; \
    }
TRACK_WIDGET(MenuItem)
TRACK_WIDGET(InputText)
TRACK_WIDGET(ColorButton)
}
#define MenuItem trackMenuItem
#define ColorButton trackColorButton
#define InputText trackInputText
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
#include "../Menu.cpp"

// Simulate a client that processes input before calling DispatchMessage.
static int clientKeys, windowKeys, editorChars, editorKeys;
static LRESULT CALLBACK game(HWND window, UINT msg, WPARAM key, LPARAM flags)
{
    if (msg >= WM_KEYFIRST && msg <= WM_KEYLAST) ++windowKeys;
    return DefWindowProcW(window, msg, key, flags);
}

static bool deliver(HWND, UINT msg, WPARAM key, LPARAM flags)
{
    if (msg == EditorInput::Utf16)
    {
        ++editorChars;
        ImGui::GetIO().AddInputCharacter(static_cast<unsigned>(key));
    }
    else ++editorKeys;
    return Menu::getInstance().consumeEditorKey(msg, key, flags);
}

static void pump(HWND window)
{
    MSG msg{};
    while ((IsWindowUnicode(window) ? PeekMessageW : PeekMessageA)(&msg, window, 0, 0, PM_REMOVE))
    {
        if (msg.message >= WM_KEYFIRST && msg.message <= WM_KEYLAST) ++clientKeys;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

static void postKey(HWND window, UINT key)
{
    assert(PostMessageW(window, WM_KEYDOWN, key, 1));
    assert(PostMessageW(window, WM_KEYUP, key, 0xc0000001));
    pump(window);
}

static void testQueue(Menu& menu, UINT closeKey)
{
    clientKeys = windowKeys = editorChars = editorKeys = 0;
    WNDCLASSW wc{};
    wc.lpfnWndProc = game;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"EditorPumpTest";
    assert(RegisterClassW(&wc));
    auto create = [&] {
        return CreateWindowW(wc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
    };
    HWND window = create(), sibling = create();
    assert(window && sibling);
    postKey(window, VK_F6);
    assert(clientKeys == 2 && windowKeys == 2);
    assert(EditorInput::start(window));
    assert(EditorInput::start(window));
    postKey(sibling, VK_F6);
    assert(clientKeys == 4 && windowKeys == 4);
    clientKeys = windowKeys = 0;
    assert(PostMessageW(window, WM_KEYDOWN, 'W', 1));
    MSG preview{};
    assert(PeekMessageW(&preview, window, WM_KEYDOWN, WM_KEYDOWN, PM_NOREMOVE));
    assert(!editorKeys);
    assert(PostMessageW(window, WM_KEYUP, 'W', 0xc0000001));
    pump(window);
    EditorInput::drain(deliver);
    assert(editorKeys == 2 && editorChars == 1);
    postKey(window, VK_F6);
    postKey(window, VK_LEFT);
    postKey(window, closeKey);
    EditorInput::drain(deliver);
    assert(!menu.IsEditLineActive());
    assert(editorKeys == 8 && editorChars == 1);
    assert(!clientKeys && !windowKeys);
    postKey(window, VK_F6);
    assert(clientKeys == 2 && windowKeys == 2);
    assert(DestroyWindow(window) && DestroyWindow(sibling));
    assert(UnregisterClassW(wc.lpszClassName, wc.hInstance));
    printf("Game queue, text, %s, shortcuts, sibling window and input restore passed\n",
           closeKey == VK_RETURN ? "Enter" : "Escape");
}



template<class Frame>
static void testSeparateWindowThread(Frame frame, CChatEntry& row, bool ansi)
{
    std::promise<HWND> ready;
    std::promise<void> start, done, finish;
    clientKeys = windowKeys = 0;
    std::thread owner([&] {
        WNDCLASSA narrow{};
        WNDCLASSW wide{};
        narrow.lpfnWndProc = wide.lpfnWndProc = game;
        narrow.hInstance = wide.hInstance = GetModuleHandleW(nullptr);
        narrow.lpszClassName = "SeparateEditorWindow";
        wide.lpszClassName = L"SeparateEditorWindow";
        const auto atom = ansi ? RegisterClassA(&narrow) : RegisterClassW(&wide);
        assert(atom);
        HWND hwnd = ansi
            ? CreateWindowA(narrow.lpszClassName, "", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, narrow.hInstance, nullptr)
            : CreateWindowW(wide.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wide.hInstance, nullptr);
        assert(hwnd);
        ready.set_value(hwnd);
        start.get_future().wait();
        for (auto ch : std::wstring(L"\u042F\u0451\u0436"))
            assert(PostMessageW(hwnd, WM_CHAR, ch, 1));
        postKey(hwnd, VK_F6);
        postKey(hwnd, VK_RETURN);
        done.set_value();
        finish.get_future().wait();
        assert(DestroyWindow(hwnd));
        assert(UnregisterClassW(wide.lpszClassName, wide.hInstance));
    });
    HWND hwnd = ready.get_future().get();
    assert(ImGui_ImplWin32_Init(hwnd));
    assert(EditorInput::start(hwnd));
    start.set_value();
    done.get_future().wait();
    assert(!clientKeys && !windowKeys);
    assert(EditorInput::drain([](HWND window, UINT msg, WPARAM key, LPARAM flags) {
        Menu::getInstance().deliverEditorInput(window, msg, key, flags);
    }) == 7);
    frame();
    frame();
    assert(strstr(row.m_szText, "\xDF\xB8\xE6"));
    assert(strstr(Menu::getInstance().editLineBuffer, u8"\u042F\u0451\u0436"));
    assert(Chat::convertToUTF8(row.m_szText) == Menu::getInstance().editLineBuffer);
    assert(!Menu::getInstance().IsEditLineActive());
    EditorInput::stop();
    ImGui_ImplWin32_Shutdown();
    finish.set_value();
    owner.join();
    printf("%s window -> Unicode queue -> ImGui -> CP1251 round trip passed\n", ansi ? "ANSI" : "Unicode");
}

int main()
{
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    std::string copied;
    io.ClipboardUserData = &copied;
    io.SetClipboardTextFn = [](void* data, const char* text) {
        *static_cast<std::string*>(data) = text;
    };
    io.DisplaySize = {1024, 768};
    io.Fonts->Build();
    io.ConfigInputTextCursorBlink = false;
    auto& menu = Menu::getInstance();
    auto& chat = Chat::getInstance();
    auto& entry = chat.pChat->m_entry[99];
    strcpy_s(entry.m_szText, "Line");
    strcpy_s(entry.m_szPrefix, "Name");
    entry.m_prefixColor = entry.m_textColor = 0xff446688;
    auto frame = [&] {
        io.ConfigInputTrickleEventQueue = !menu.finishKey;
        ImGui::NewFrame();
        io.ConfigInputTrickleEventQueue = true;
        menu.Render();
        ImGui::Render();
    };
    auto click = [&](ImVec2 pos) {
        POINT point{static_cast<long>(pos.x), static_cast<long>(pos.y)};
        menu.updatePointer(true, point, false, false);
        frame();
        menu.updatePointer(true, point, true, false);
        frame();
        menu.updatePointer(true, point, false, false);
        frame();
        frame();
        frame();
    };
    auto open = [&] {
        chat.mSelectedEntry = 99;
        io.AddMousePosEvent(210, 135);
        frame();
        assert(menu.updatePointer(true, {210, 135}, false, true));
        menu.ShowPopup();
        frame();
        assert(!menu.updatePointer(true, {210, 135}, false, true));
        frame();
        assert(!menu.updatePointer(true, {210, 135}, false, false));
        frame();
        frame();
        frame();
        assert(menu.IsPopupActive());
    };
    open();
    click(targets.at("Copy"));
    assert(copied == "Name Line");
    open();
    click(targets.at("Edit"));
    assert(menu.IsEditLineActive());
    frame();
    assert(io.WantTextInput);
    testSeparateWindowThread(frame, entry, true);
    strcpy_s(entry.m_szText, "Line");
    open();
    click(targets.at("Edit"));
    frame();
    testSeparateWindowThread(frame, entry, false);
    open();
    click(targets.at("Edit"));
    frame();
    const std::string before = entry.m_szText;
    assert(menu.consumeEditorKey(WM_KEYDOWN, 'W', 0));
    assert(menu.consumeEditorKey(WM_CHAR, 'w', 0));
    assert(menu.consumeEditorKey(WM_KEYUP, 'W', 0));
    click(targets.at("##PrefixText"));
    for (auto ch : std::wstring(L"\u041F\u0440\u0438\u0432\u0435\u0442"))
        menu.deliverEditorInput(nullptr, EditorInput::Utf16, ch, 1);
    io.AddInputCharactersUTF8("X");
    frame();
    assert(strchr(entry.m_szPrefix, 'X'));
    assert(strstr(entry.m_szPrefix, "\xCF\xF0\xE8\xE2\xE5\xF2"));
    assert(Chat::convertToUTF8(entry.m_szPrefix) == menu.editPrefixBuffer);
    assert(Chat::convertFromUTF8(u8"\uD55C").empty());
    std::string overflow(60, 'Z');
    io.AddInputCharactersUTF8(overflow.c_str());
    frame();
    assert(!strchr(entry.m_szPrefix, 'Z') && entry.m_szText == before);
    click(targets.at("##ChatLine"));
    io.AddInputCharactersUTF8("Y");
    frame();
    assert(strchr(entry.m_szText, 'Y'));
    for (auto key : {"##PrefixColorBtn", "ColorButton"})
    {
        click(targets.at(key));
        assert(menu.IsColorPopupActive());
        assert(menu.consumeEditorKey(WM_KEYDOWN, VK_ESCAPE, 0));
        io.AddKeyEvent(ImGuiKey_Escape, true);
        frame();
        frame();
        io.AddKeyEvent(ImGuiKey_Escape, false);
        frame();
        assert(!menu.IsColorPopupActive());
        assert(menu.consumeEditorKey(WM_KEYUP, VK_ESCAPE, 0));
        assert(menu.IsEditLineActive());
    }
    testQueue(menu, VK_RETURN);
    assert(!menu.consumeEditorKey(WM_KEYDOWN, VK_RETURN, 0));
    frame();
    assert(!menu.IsEditLineActive() && chat.mode == 3);
    open();
    click(targets.at("Edit"));
    testQueue(menu, VK_ESCAPE);
    assert(!menu.IsEditLineActive());
    frame();
    open();
    click(targets.at("Delete"));
    assert(Chat::deleted == 99);
    open();
    click(targets.at("Clear"));
    assert(Chat::cleared);
    puts("Copy, Enter, Escape, Edit, prefix, text, field limits, both color popups, cursor restore, Delete and Clear passed");
    ImGui::DestroyContext();
}
