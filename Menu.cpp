#include "Menu.h"
#include "EditorInput.h"

#undef max
#undef min

ImVec4 Menu::ARGBToImVec4(const uint32_t& color)
{
	const float
		a = (color >> 24 & 0xFF) / 255.0f,
		r = (color >> 16 & 0xFF) / 255.0f,
		g = (color >> 8 & 0xFF) / 255.0f,
		b = (color & 0xFF) / 255.0f;

	return ImVec4(r, g, b, a);
}

uint32_t Menu::ImVec4ToARGB(const ImVec4& color)
{
	const uint32_t
		a = static_cast<uint32_t>(color.w * 255.0f) & 0xFF,
		r = static_cast<uint32_t>(color.x * 255.0f) & 0xFF,
		g = static_cast<uint32_t>(color.y * 255.0f) & 0xFF,
		b = static_cast<uint32_t>(color.z * 255.0f) & 0xFF;

	return (a << 24) | (r << 16) | (g << 8) | b;
}

namespace {
// Reject a whole edit that cannot fit the client field. Keep the last
// accepted UTF-8 value in sync with both ImGui and the chat history.
template<size_t N, size_t M>
void editField(const char* label, char (&buffer)[N], char (&field)[M])
{
	struct State { char* field; };
	State state{field};
	ImGui::InputText(label, buffer, N, ImGuiInputTextFlags_CallbackEdit,
		[](ImGuiInputTextCallbackData* data) -> int {
			auto& state = *static_cast<State*>(data->UserData);
			const std::string encoded = Chat::convertFromUTF8(data->Buf);
			if (encoded.size() >= M || (encoded.empty() && data->BufTextLen))
			{
				const auto previous = Chat::convertToUTF8(state.field);
				data->DeleteChars(0, data->BufTextLen);
				data->InsertChars(0, previous.c_str());
				return 0;
			}
			memcpy(state.field, encoded.c_str(), encoded.size() + 1);
			Chat::chatUpdate();
			return 0;
		}, &state);
}
}

bool Menu::updatePointer(bool active, POINT cursor, bool left, bool right)
{
	const bool pressed = right && !rightDown;
	rightDown = right;
	if (!active)
	{
		rowPopup.pending = false;
		return false;
	}
	// The game may consume button messages. ImGui deduplicates button
	// states against its event queue, preserving short Win32 clicks.
	auto& io = ImGui::GetIO();
	io.AddMousePosEvent(static_cast<float>(cursor.x), static_cast<float>(cursor.y));
	io.AddMouseButtonEvent(ImGuiMouseButton_Left, left);
	io.AddMouseButtonEvent(ImGuiMouseButton_Right, right);
	return pressed;
}

void Menu::Render()
{
	const auto& mSelectedLine = Chat::getInstance().mSelectedEntry;

	const auto& io = ImGui::GetIO();
	
	if (IsEditLineActive() && mSelectedLine < 0) CloseEditLine();
	if (IsEditLineActive()) Chat::setSampCursorMode(2);
	const int cursorMode = Chat::getSampCursorMode();
	const bool cursorEnabled = cursorMode >= 2 && cursorMode <= 3;

	// Stop render
	if (Chat::isGTAMenuActive()) return;
	if (!cursorEnabled && !IsPopupActive()) return;
	if (cursorEnabled && Chat::getInstance().pChat && Chat::isInputOpen())
	{
		const RECT handle = Chat::getMoveHandleRect();
		const bool hovered = Chat::isMoveHandleHovered() || Chat::getInstance().mDragging;
		auto* draw = ImGui::GetForegroundDrawList();
		const float x = (handle.left + handle.right) * 0.5f;
		const float y = (handle.top + handle.bottom) * 0.5f;
		const ImVec2 topLeft(x - 5.0f, y - 5.0f);
		const ImVec2 bottomRight(x + 5.0f, y + 5.0f);
		draw->AddRectFilled(topLeft, bottomRight,
			hovered ? IM_COL32(235, 235, 235, 170) : IM_COL32(210, 210, 210, 30));
		draw->AddRect(topLeft, bottomRight,
			hovered ? IM_COL32(235, 235, 235, 230) : IM_COL32(210, 210, 210, 85));
	}

	if (mSelectedLine > -1)
	{
		auto* position = Chat::getInstance().getChatEntryManager().getByEntryId(mSelectedLine);
		if (position)
		{
			const auto& rect = position->rect;
			const float x = static_cast<float>(rect.x1) - 7.0f;
			const float y = (rect.y1 + rect.y2) * 0.5f;
			auto* draw = ImGui::GetForegroundDrawList();
			const ImVec2 a(x - 5, y - 4), b(x, y), c(x - 5, y + 4);
			draw->AddLine(a, b, IM_COL32_BLACK, 4.f);
			draw->AddLine(b, c, IM_COL32_BLACK, 4.f);
			draw->AddLine(a, b, IM_COL32_WHITE, 2.f);
			draw->AddLine(b, c, IM_COL32_WHITE, 2.f);
		}
	}

	const auto& chat = Chat::getInstance();
	if (ImGui::Begin("##PopupWrapper", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoTitleBar))
	{
		popupActive = rowPopup.begin(rightDown, mSelectedLine >= 0);
		if (popupActive)
		{
			if (chat.mSelectedEntry != -1)
			{
				ImGui::PushItemWidth(350.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12.0f, 12.0f));
				ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.12f, 0.12f, 0.12f, 0.9f));
				ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.5f, 0.5f, 0.5f, 1.0f));
				if (ImGui::MenuItem("Copy"))
				{
					const bool with_colors = (GetKeyState(VK_SHIFT) & 0x8000) != 0; // Hold shift

					const auto& entry = chat.pChat->m_entry[chat.mSelectedEntry];
					
					std::string text;
					if (entry.m_prefixColor != 0 && entry.m_szPrefix[0] != '\0')
					{
						text += entry.m_szPrefix;
						text += " ";
					}
					text += entry.m_szText;

					if (!with_colors)
					{
						for (size_t pos = 0; pos + 7 < text.size();)
						{
							if (text[pos] == '{' && text[pos + 7] == '}')
							{
								bool is_hex = true;
								for (size_t i = 1; i < 7; ++i)
								{
									if (!std::isxdigit(static_cast<unsigned char>(text[pos + i])))
									{
										is_hex = false;
										break;
									}
								}
								if (is_hex)
								{
									text.erase(pos, 8);
									continue;
								}
							}
							++pos;
						}
					}
					ImGui::SetClipboardText(Chat::convertToUTF8(text).c_str());
				}
				if (ImGui::MenuItem(u8"Delete"))
				{
					Chat::sampDeleteChatLine(chat.mSelectedEntry);
				}
				if (ImGui::MenuItem("Edit"))
				{
					const auto& pChat = Chat::getInstance().pChat;

					auto& chatEntry = pChat->m_entry[chat.mSelectedEntry];

					// text
					strcpy_s(editLineBuffer, chat.convertToUTF8(chatEntry.m_szText).c_str());
					editLineColor = ARGBToImVec4(chatEntry.m_textColor);

					// prefix
					strcpy_s(editPrefixBuffer, chat.convertToUTF8(chatEntry.m_szPrefix).c_str());
					editPrefixColor = ARGBToImVec4(chatEntry.m_prefixColor);

					previousCursorMode = cursorMode;
					editLineActive = true;
				}
				if (ImGui::MenuItem("Clear"))
				{
					Chat::sampDeleteChatLineAll();
				}
				ImGui::PopItemWidth();
				ImGui::PopStyleVar();
				ImGui::PopStyleColor(2);
			}

			ImGui::EndPopup();
		}
	}
	ImGui::End();

	if (IsEditLineActive() && chat.mSelectedEntry > -1)
	{
		colorPopupActive = false;
		ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * .5f, io.DisplaySize.y * .5f), ImGuiCond_Always, ImVec2(.5f, .5f));
		ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.12f, 0.12f, 0.12f, 0.9f));
		if (ImGui::Begin("##EditLine", &editLineActive, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoBackground))
		{
			ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 4.0f));
			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 12.0f));
			ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, ImVec4(0.5f, 0.5f, 0.5f, 1.0f));
			ImGui::PushItemWidth(io.DisplaySize.x * (750.0f / 1920));

			const bool hasPrefix = (chat.pChat->m_entry[mSelectedLine].m_prefixColor != 0);
			
			if (hasPrefix)
			{
				// ----- Prefix color button -----
				if (ImGui::ColorButton("##PrefixColorBtn", editPrefixColor, ImGuiColorEditFlags_NoTooltip))
				{
					ImGui::OpenPopup("##PrefixColorPopup");
				}

				if (ImGui::BeginPopup("##PrefixColorPopup"))
				{
					colorPopupActive = true;
					if (ImGui::ColorPicker3("##PrefixPicker",
						(float*)&editPrefixColor,
						ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoSmallPreview))
					{
						auto& entry = chat.pChat->m_entry[mSelectedLine];
						entry.m_prefixColor = ImVec4ToARGB(editPrefixColor);
						chat.chatUpdate();
					}
					if (dismissPicker) ImGui::CloseCurrentPopup();
					ImGui::EndPopup();
				}

				ImGui::SameLine(0.0f, 5.0f);

				// ----- Prefix text -----
				editField("##PrefixText", editPrefixBuffer, chat.pChat->m_entry[mSelectedLine].m_szPrefix);

				// ----- Outline -----
				ImVec2 pos = ImGui::GetItemRectMin();
				ImVec2 size = ImGui::GetItemRectSize();
				ImGui::GetWindowDrawList()->AddRect(
					pos,
					ImVec2(pos.x + size.x, pos.y + size.y),
					IM_COL32(255, 255, 255, 255)
				);
			}

			if (ImGui::ColorButton("ColorButton", editLineColor, ImGuiColorEditFlags_NoTooltip))
			{
				ImGui::OpenPopup("ColorPickerPopup");
			}

			if (ImGui::BeginPopup("ColorPickerPopup"))
			{
				this->colorPopupActive = true;
				if (ImGui::ColorPicker3("##picker", (float*)&editLineColor, ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoSmallPreview))
				{
					auto& pChat = chat.pChat;
					pChat->m_entry[mSelectedLine].m_textColor = ImVec4ToARGB(editLineColor);
					chat.chatUpdate();
				}
				if (dismissPicker) ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
			dismissPicker = false;

			ImGui::SameLine(0.0f, 5.0f);

			if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
			editField("##ChatLine", editLineBuffer, chat.pChat->m_entry[mSelectedLine].m_szText);

			// Input outline
			ImVec2 inputPos = ImGui::GetItemRectMin();
			ImVec2 inputSize = ImGui::GetItemRectSize();
			ImDrawList* drawList = ImGui::GetWindowDrawList();
			drawList->AddRect(inputPos, ImVec2(inputPos.x + inputSize.x, inputPos.y + inputSize.y), IM_COL32(255, 255, 255, 255));

			ImGui::PopItemWidth();
			ImGui::PopStyleVar(2);
			ImGui::PopStyleColor();
		}
		ImGui::End();
		ImGui::PopStyleColor();
	}
	// Render the last input changes before releasing the game window.
	if (finishKey) CloseEditLine();
}

void Menu::RebuildFonts()
{
	if (!ImGui::GetCurrentContext()) return;

	std::string fontPath(256, '\0');

	if (SHGetSpecialFolderPathA(Chat::getGameHWND(), fontPath.data(), CSIDL_FONTS, false))
	{
		ImGui_ImplDX9_InvalidateDeviceObjects();

		fontPath.resize(fontPath.find('\0'));
		fontPath += "\\";

		std::string fontFileName{ Chat::getFontRelativePathByName(Chat::getSampFontName()) };
		if (fontFileName.empty() || fontFileName.find("arial") != std::string::npos) fontFileName = "ArialBd.ttf";
		fontPath += fontFileName;

		auto& io = ImGui::GetIO();
		ImVector<ImWchar> ranges;
		ImFontGlyphRangesBuilder builder;
		io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
		builder.AddRanges(io.Fonts->GetGlyphRangesCyrillic());
		builder.AddText(u8"‚„…†‡ˆ‰‹‘’“”•–—™›¹");
		builder.BuildRanges(&ranges);

		ImFontConfig cfg;
		cfg.FontBuilderFlags |= ImGuiFreeTypeBuilderFlags_LightHinting | ImGuiFreeTypeBuilderFlags_ForceAutoHint;
		io.Fonts->Clear();
		io.Fonts->AddFontFromFileTTF(fontPath.c_str(), Chat::getSampFontSize() - 2, &cfg, ranges.Data);
		io.Fonts->Build();

		ImGui::GetStyle().ItemSpacing.y = 2;

		ImGui_ImplDX9_CreateDeviceObjects();
	}
}

void Menu::ShowPopup()
{
	rowPopup.pending = true;
}

bool Menu::IsPopupActive() const
{
	return popupActive;
}

bool Menu::IsEditLineActive() const
{
	return editLineActive;
}

bool Menu::IsColorPopupActive() const
{
	return this->colorPopupActive;
}

void Menu::deliverEditorInput(HWND window, UINT msg, WPARAM key, LPARAM flags)
{
	if (!editLineActive) return;
	if (msg == EditorInput::Utf16)
	{
		if (key && key <= 0xffff && key != VK_ESCAPE && key != VK_RETURN)
			ImGui::GetIO().AddInputCharacterUTF16(static_cast<ImWchar16>(key));
		return;
	}
	if ((msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_CHAR) &&
		(key == VK_ESCAPE || key == VK_RETURN))
	{
		// Escape must not revert the ImGui text buffer. Keep the editor alive
		// through this frame for characters generated by TranslateMessage.
		if (msg == WM_KEYUP && closeKey == key)
			finishKey = key;
		else
			consumeEditorKey(msg, key, flags);
		return;
	}
	ImGui_ImplWin32_WndProcHandler(window, msg, key, flags);
}

bool Menu::consumeEditorKey(UINT msg, WPARAM key, LPARAM flags)
{
	if (msg == WM_KILLFOCUS) closeKey = 0;
	if (!editLineActive || (msg != WM_CHAR && msg != WM_DEADCHAR && msg != WM_KEYDOWN && msg != WM_KEYUP)) return false;
	if (key == VK_RETURN || key == VK_ESCAPE)
	{
		// Escape may dismiss a color picker between key down and key up.
		if (msg == WM_KEYDOWN && !(flags & (1L << 30)))
		{
			closeKey = colorPopupActive ? 0 : key;
			dismissPicker = colorPopupActive;
		}
		if (msg == WM_KEYUP && closeKey == key)
			CloseEditLine();
	}
	return true;
}

void Menu::CloseEditLine()
{
	EditorInput::stop();
	finishKey = closeKey = 0;
	dismissPicker = false;
	this->editLineActive = false;
	colorPopupActive = false;
	Chat::setSampCursorMode(Chat::isInputOpen() ? previousCursorMode : 0);
	Chat::getInstance().mSelectedEntry = -1;
}
