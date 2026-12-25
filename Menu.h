#ifndef MENU_H
#define MENU_H

#include "pch.h"
#include <freetype/imgui_freetype.h>

#include "Chat.h"
#include "RowPopup.h"
#include "imgui_impl_dx9.h"

class Menu
{
private:
    ImVec4          ARGBToImVec4(const uint32_t& color);
    uint32_t        ImVec4ToARGB(const ImVec4& color);
public:
    bool            imguiInited = false;
    RowPopup        rowPopup;
    bool            rightDown = false;

    bool            popupActive = false;
    bool            editLineActive = false;
    WPARAM          finishKey = 0;
    WPARAM          closeKey = 0;
    int             previousCursorMode = 0;
    bool            dismissPicker = false;
    bool            colorPopupActive = false;

    char            editLineBuffer[4 * 144]{};
    char            editPrefixBuffer[4 * 28]{};
    ImVec4          editPrefixColor{1.0f, 1.0f, 1.0f, 1.0f};
    ImVec4          editLineColor{1.0f, 1.0f, 1.0f, 1.0f};

	Menu() = default;

	static Menu& getInstance()
	{
		static auto menu = Menu();
		return menu;
	}

    bool                        updatePointer(bool active, POINT cursor, bool left, bool right);
    void                        Render();
    static void                 RebuildFonts();

    void                        ShowPopup();
    void                        deliverEditorInput(HWND window, UINT msg, WPARAM key, LPARAM flags);
    bool                        consumeEditorKey(UINT msg, WPARAM key, LPARAM flags);
    void                        CloseEditLine();

    bool                        IsPopupActive() const;
    bool                        IsEditLineActive() const;
    bool                        IsColorPopupActive() const;
};

#endif
