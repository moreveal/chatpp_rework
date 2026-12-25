#include "../RowPopup.h"
#include <cassert>
#include <cstdio>

#ifdef NDEBUG
#error Run the popup test with assertions enabled
#endif

int main()
{
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1024, 768};
    io.Fonts->Build();
    io.AddMousePosEvent(500, 300);
    RowPopup popup;
    auto frame = [&](bool down, bool valid = true) {
        ImGui::NewFrame();
        ImGui::Begin("##PopupWrapper");
        bool visible = popup.begin(down, valid);
        if (visible)
        {
            ImGui::MenuItem("Copy");
            ImGui::EndPopup();
        }
        ImGui::End();
        ImGui::Render();
        return visible;
    };
    frame(false);
    frame(false);
    for (int mode = 0; mode < 3; ++mode)
    {
        popup.pending = true;
        if (mode != 2) io.AddMouseButtonEvent(1, true);
        if (mode == 1) io.AddMouseButtonEvent(1, false);
        assert(!frame(mode != 1));
        assert(popup.pending);
        if (mode == 0) io.AddMouseButtonEvent(1, false);
        assert(frame(false));
        assert(!popup.pending);
        for (int i = 0; i < 4; ++i) assert(frame(false));
        assert(!frame(false, false));
        assert(!frame(false));
    }
    puts("Held, quick and polled clicks passed");
    ImGui::DestroyContext();
}
