# Chat++ interaction tests

Run from the repository root in an x86 MSVC developer prompt. Keep assertions enabled. Both tests use the bundled ImGui sources and run without a game or graphics device.

```bat
if not exist Output mkdir Output
set "UI=Include\imgui\imgui.cpp Include\imgui\imgui_widgets.cpp Include\imgui\imgui_tables.cpp Include\imgui\imgui_draw.cpp Include\imgui\misc\freetype\imgui_freetype.cpp"
set "LIBS=Include\imgui\misc\freetype\freetype.lib user32.lib imm32.lib shell32.lib gdi32.lib dwmapi.lib"
cl /std:c++17 /EHsc /O2 /MD /DWIN32 /IInclude /IInclude\kthook /IInclude\imgui /IInclude\imgui\misc tests\Menu.cpp ChatEntryManager.cpp Include\imgui\imgui_impl_win32.cpp %UI% /FoOutput\ /Fe:Output\MenuTest.exe /link %LIBS%
Output\MenuTest.exe
cl /std:c++17 /EHsc /O2 /MD /IInclude\imgui /IInclude\imgui\misc tests\RowPopup.cpp %UI% /FoOutput\ /Fe:Output\Popup.exe /link %LIBS%
Output\Popup.exe
```

MenuTest runs the production menu against an in-memory chat. It sends pointer states directly, without window messages. Copy uses a private test clipboard. A separate window thread exercises ANSI and Unicode message pumps with Cyrillic text followed by Enter in the same frame. The message and prefix must round-trip through the production CP1251 conversion and ImGui UTF-8 fields. Two hidden windows exercise the editor queue with synthetic input. The test checks pre-dispatch delivery, character generation, Enter, Escape, sibling window isolation and input restoration. The popup test covers queued clicks and buttons held across frames. See the root README for the separate window chain and client file checks.

## Native window chain

From the same x86 developer prompt, run the bundled kthook against a test procedure in the test executable. No game is needed.

```bat
cl /std:c++17 /EHsc /O2 /MD /DWIN32 /IInclude /IInclude\kthook /IInclude\imgui /IInclude\imgui\misc tests\WindowChain.cpp Include\hde\hde32.c /FoOutput\ /Fe:Output\WindowChain.exe /link user32.lib
Output\WindowChain.exe
```

Check that normal messages reach both handlers and the original procedure, editor keystrokes stay in the editor, and removal restores the earlier handler.
