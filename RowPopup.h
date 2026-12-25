#pragma once

#include "imgui.h"

// Pin the row on press. ImGui dismisses popups on the right-click frame,
// so wait for both the physical button and the queued ImGui press to clear.
class RowPopup
{
public:
    bool pending = false;

    bool begin(bool physicalDown, bool validRow)
    {
        constexpr auto name = "TextContextMenu";
        if (!validRow) pending = false;
        if (pending && !physicalDown && !ImGui::IsMouseDown(ImGuiMouseButton_Right) &&
            !ImGui::IsMouseClicked(ImGuiMouseButton_Right))
        {
            pending = false;
            ImGui::OpenPopup(name);
        }
        if (!ImGui::BeginPopup(name)) return false;
        if (validRow) return true;
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return false;
    }
};
