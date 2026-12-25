#include "Chat.h"
#include "EditorInput.h"

#include <iostream>
#include <algorithm>
#include <array>
#include <sstream>

#undef min
#undef max

#include "ChatEntryManager.h"
#include "Menu.h"
#include "SampSymbols.h"

struct LineVertex
{
	float x, y, z, rhw;
	D3DCOLOR color;
};

#define LINE_FVF (D3DFVF_XYZRHW | D3DFVF_DIFFUSE)

struct Rect
{
	DWORD top, bottom, left, right;
};

namespace {
bool patchBytes(uintptr_t address, const std::vector<unsigned char>& expected, const std::vector<unsigned char>& replacement)
{
	if (!address || expected.size() != replacement.size()) return false;
	if (memcmp(reinterpret_cast<void*>(address), replacement.data(), replacement.size()) == 0) return true;
	if (memcmp(reinterpret_cast<void*>(address), expected.data(), expected.size()) != 0) return false;
	return SetPatch(address, replacement);
}
}

void Chat::InitializeSamp()
{
	static bool initialized = false;
	if (initialized || !resolveSampSymbols(GetModuleHandleW(L"samp.dll"))) return;
	auto& instance = getInstance();
	const auto pageSize = SAMPGetAddress(SAMP_ADDRESS_COMMAND_SET_PAGESIZE);
	const auto pageHint = SAMPGetAddress(SAMP_ADDRESS_COMMAND_SET_PAGESIZE_HINT);
	if (!patchBytes(pageSize + 0x2F, {0x83, 0xFE, 0x14}, {0x83, 0xFE, 0x40}) ||
		!patchBytes(pageHint + 0xD, {'2', '0'}, {'6', '4'})) return;
	loadPosition();
	if (const auto proc = findChatWindowProc(GetModuleHandleW(L"samp.dll")))
	{
		instance.mSampWindow.set_dest(proc);
		instance.mSampWindow.set_cb(&SampWindowProc);
		instance.mNativeMessages = instance.mSampWindow.install();
	}
	SetHook(instance.mChatRenderHook, SAMPGetAddress(SAMP_ADDRESS_CHAT_RENDER), &CChat__Render);
	SetHook(instance.mChatDrawHook, SAMPGetAddress(SAMP_ADDRESS_CHAT_DRAW), &CChat__Draw);
	SetHook(instance.mInputOpenHook, SAMPGetAddress(SAMP_ADDRESS_INPUT_OPEN), &CInput__Open);
	SetHook(instance.mChatRenderEntryHook, SAMPGetAddress(SAMP_ADDRESS_CHAT_RENDER_ENTRY), &CChat__RenderEntry);
	SetHook(instance.mChatAddEntryHook, SAMPGetAddress(SAMP_ADDRESS_CHAT_ADD_ENTRY), &CChat__AddEntry);
	SetHook(instance.mChatRecalcFontSizeHook, SAMPGetAddress(SAMP_ADDRESS_RECALC_FONTSIZE), &CChat__RecalcFontSize);
	initialized = true;
}

bool Chat::isGTAMenuActive()
{
	const auto game = *reinterpret_cast<void**>(SAMPGetAddress(SAMP_ADDRESS_GLOBAL_GAME_PTR));
	if (!game) return false;
	return reinterpret_cast<int(__thiscall*)(void*)>(SAMPGetAddress(SAMP_ADDRESS_GAME_MENU_VISIBLE))(game) != 0;
}

HWND Chat::getGameHWND()
{
	return getInstance().mGameWindow;
}

RECT Chat::getMoveHandleRect()
{
	const auto& instance = getInstance();
	if (!instance.pChat) return RECT{};
	int left = 6 + instance.mOffsetX;
	int top = static_cast<int>(instance.pChat->m_nWindowBottom) + instance.mOffsetY + 5;
	RECT client{};
	if (instance.mGameWindow && GetClientRect(instance.mGameWindow, &client))
	{
		left = std::clamp(left, 0, std::max(0, static_cast<int>(client.right) - 22));
		top = std::clamp(top, 0, std::max(0, static_cast<int>(client.bottom) - 30));
	}
	return RECT{left, top, left + 22, top + 30};
}

bool Chat::isInputOpen()
{
	const auto* input = reinterpret_cast<const uint8_t*>(getInstance().mInput);
	return input && *reinterpret_cast<const int*>(input + 0x14E0) != 0;
}

bool Chat::isMoveHandleHovered()
{
	const auto& instance = getInstance();
	if (!instance.mGameWindow || !instance.pChat) return false;
	POINT point{};
	if (!GetCursorPos(&point) || !ScreenToClient(instance.mGameWindow, &point)) return false;
	const RECT handle = getMoveHandleRect();
	return PtInRect(&handle, point) != FALSE;
}

void Chat::updateMoveDrag()
{
	auto& instance = getInstance();
	const bool buttonDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
	const int cursorMode = getSampCursorMode();
	const bool active = instance.mGameWindow && GetForegroundWindow() == instance.mGameWindow &&
		instance.pChat && isInputOpen() && cursorMode >= 2 && cursorMode <= 3 && !isGTAMenuActive();
	POINT point{};
	const bool hasPoint = active && GetCursorPos(&point) && ScreenToClient(instance.mGameWindow, &point);

	if (instance.mDragging)
	{
		if (!buttonDown || !hasPoint)
		{
			instance.mDragging = false;
			savePosition();
		}
		else
		{
			movePosition(point.x - instance.mLastMouse.x, point.y - instance.mLastMouse.y);
			instance.mLastMouse = point;
		}
	}
	else if (hasPoint && buttonDown && !instance.mMouseButtonWasDown &&
		!Menu::getInstance().IsPopupActive() && !Menu::getInstance().IsEditLineActive())
	{
		const RECT handle = getMoveHandleRect();
		if (PtInRect(&handle, point))
		{
			instance.mDragging = true;
			instance.mLastMouse = point;
			instance.mSelectedEntry = -1;
		}
	}
	instance.mMouseButtonWasDown = buttonDown;
}

void Chat::setModule(HMODULE module)
{
	getInstance().mModule = module;
}

static std::string positionFilePath(HMODULE module)
{
	char path[MAX_PATH]{};
	if (!module || !GetModuleFileNameA(module, path, MAX_PATH)) return {};
	std::string result(path);
	const auto extension = result.find_last_of('.');
	if (extension != std::string::npos) result.resize(extension);
	return result + ".ini";
}

void Chat::loadPosition()
{
	auto& instance = getInstance();
	const auto path = positionFilePath(instance.mModule);
	if (path.empty()) return;
	instance.mOffsetX = GetPrivateProfileIntA("ChatPosition", "OffsetX", 0, path.c_str());
	instance.mOffsetY = GetPrivateProfileIntA("ChatPosition", "OffsetY", 0, path.c_str());
}

void Chat::savePosition()
{
	const auto& instance = getInstance();
	const auto path = positionFilePath(instance.mModule);
	if (path.empty()) return;
	WritePrivateProfileStringA("ChatPosition", "OffsetX", std::to_string(instance.mOffsetX).c_str(), path.c_str());
	WritePrivateProfileStringA("ChatPosition", "OffsetY", std::to_string(instance.mOffsetY).c_str(), path.c_str());
}

void Chat::movePosition(int dx, int dy)
{
	auto& instance = getInstance();
	if (!instance.pChat || !instance.mGameWindow) return;
	RECT client{};
	if (!GetClientRect(instance.mGameWindow, &client)) return;
	int contentRight = 600;
	if (instance.mInput)
	{
		auto* inputBytes = reinterpret_cast<uint8_t*>(instance.mInput);
		auto* editbox = *reinterpret_cast<uint8_t**>(inputBytes + 8);
		if (editbox)
			contentRight = std::max(contentRight, 100 + *reinterpret_cast<int*>(editbox + 16));
	}
	if (instance.pChat->m_pGameUi)
	{
		const auto* dialog = reinterpret_cast<const uint8_t*>(instance.pChat->m_pGameUi);
		const int dialogWidth = *reinterpret_cast<const int*>(dialog + 0x11E);
		if (dialogWidth > 0 && dialogWidth < client.right)
			contentRight = std::max(contentRight, dialogWidth);
	}
	// The content may leave the screen; keep only the drag handle reachable.
	const int minX = -contentRight + 22;
	const int maxX = static_cast<int>(client.right) - 22;
	const int minY = -static_cast<int>(instance.pChat->m_nWindowBottom) - 30;
	const int maxY = static_cast<int>(client.bottom) - 30;
	const int nextX = std::clamp(instance.mOffsetX + dx, minX, std::max(minX, maxX));
	const int nextY = std::clamp(instance.mOffsetY + dy, minY, std::max(minY, maxY));
	instance.mChatEntryManager.translate(nextX - instance.mOffsetX, nextY - instance.mOffsetY);
	instance.mOffsetX = nextX;
	instance.mOffsetY = nextY;
	relocateDialog();
}

void Chat::relocateDialog()
{
	auto& instance = getInstance();
	if (!instance.pChat || !instance.pChat->m_pGameUi) return;
	// The scrollbar and input box share SA-MP's game UI dialog. Move its origin
	// so drawing and mouse hit tests use the same coordinates.
	auto* dialog = reinterpret_cast<uint8_t*>(instance.pChat->m_pGameUi);
	*reinterpret_cast<int*>(dialog + 0x116) = instance.mOffsetX;
	*reinterpret_cast<int*>(dialog + 0x11A) = instance.mOffsetY;
}

ChatEntryManager& Chat::getChatEntryManager()
{
	return getInstance().mChatEntryManager;
}

int Chat::getSampCursorMode()
{
	const auto CGame = *reinterpret_cast<uintptr_t*>(SAMPGetAddress(SAMP_ADDRESS_GLOBAL_GAME_PTR));
	if (!CGame) return 0;

	return *reinterpret_cast<int*>(CGame + SAMPGetOffset(SAMP_OFFSET_GLOBAL_GAME_MOUSEMODE));
}

void Chat::setSampCursorMode(const int nMode)
{
	const auto CGame = *reinterpret_cast<uintptr_t*>(SAMPGetAddress(SAMP_ADDRESS_GLOBAL_GAME_PTR));
	if (!CGame || getSampCursorMode() == nMode) return;

	const auto setCursorModeFunc = reinterpret_cast<dGameSetCursorMode>(SAMPGetAddress(SAMP_ADDRESS_GAME_SET_CURSOR_MODE));
	setCursorModeFunc(reinterpret_cast<void*>(CGame), nMode, 0);
}

float Chat::getSampFontSize()
{
	return static_cast<float>(reinterpret_cast<int(*)()>(SAMPGetAddress(SAMP_ADDRESS_FONTSIZE_VALUE))());
}

float Chat::getSampFontSizeParam()
{
	return (getSampFontSize() - 20) / 2;
}

char* Chat::getSampFontName()
{
	return reinterpret_cast<char* (*)()>(SAMPGetAddress(SAMP_ADDRESS_CHAT_GET_FONTFACE))();
}

std::string Chat::getFontRelativePathByName(const std::string& fontName)
{
	HKEY hKey;
	const char* subKey = "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts";
	LONG result = RegOpenKeyExA(HKEY_LOCAL_MACHINE, subKey, 0, KEY_READ, &hKey);

	if (result != ERROR_SUCCESS) return std::string{};

	char value[512];
	DWORD valueLength = sizeof(value);
	const std::string fontRegistryName = fontName + " (TrueType)";

	result = RegQueryValueExA(hKey, fontRegistryName.c_str(), nullptr, nullptr, (LPBYTE)value, &valueLength);

	if (result != ERROR_SUCCESS) {
		RegCloseKey(hKey);
		return std::string{};
	}

	RegCloseKey(hKey);

	std::string fontPath = value;
	return fontPath;
}

void Chat::chatUpdate()
{
	const auto& pChat = getInstance().pChat;
	if (pChat == nullptr) return;

	pChat->m_bRedraw = 1;
	reinterpret_cast<int(__thiscall*)(void*)>(SAMPGetAddress(SAMP_ADDRESS_CHAT_RENDER))(pChat);
}

void Chat::sampDeleteChatLine(const int& id)
{
	const auto& pChat = getInstance().pChat;
	
	for (int i = id; i > 0; --i)
		pChat->m_entry[i] = pChat->m_entry[i - 1];

	pChat->m_entry[0] = CChatEntry();

	getInstance().chatUpdate();
}

void Chat::sampDeleteChatLineAll()
{
	const auto& pChat = getInstance().pChat;
	
	for (auto& entry : pChat->m_entry)
		entry = CChatEntry();

	getInstance().chatUpdate();
}

static bool selectRow(POINT point)
{
	auto& chat = Chat::getInstance();
	auto& menu = Menu::getInstance();
	if (menu.rowPopup.pending || menu.IsPopupActive() || menu.IsEditLineActive()) return false;
	chat.mSelectedEntry = -1;
	if (chat.mDragging || !chat.pChat || !chat.pChat->m_nMode ||
		GetForegroundWindow() != chat.mGameWindow) return false;
	const int mode = Chat::getSampCursorMode();
	if (mode < 2 || mode > 3 || Chat::isGTAMenuActive()) return false;
	const int slot = chat.mChatEntryManager.getEntryIdByScreenCoords(point.x, point.y);
	if (slot < 0 || slot >= 100) return false;
	const auto& row = chat.pChat->m_entry[slot];
	if (!row.m_szText[0] && !row.m_szPrefix[0]) return false;
	chat.mSelectedEntry = slot;
	return true;
}

static void editorMessage(HWND window, UINT msg, WPARAM key, LPARAM flags)
{
	Menu::getInstance().deliverEditorInput(window, msg, key, flags);
}

static bool handleWindowMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (msg == WM_NCDESTROY)
	{
		EditorInput::stop();
		Chat::getInstance().mWindowMessages.detach(hwnd);
		return false;
	}
	auto& menu = Menu::getInstance();

	if (EditorInput::accept(hwnd, msg, wParam, lParam)) return true;

	// ImGui key handle
	if (menu.imguiInited) ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam);

	if ((msg == WM_RBUTTONDOWN || msg == WM_RBUTTONDBLCLK) && selectRow({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)}))
		menu.ShowPopup();

	// ImGui has received the key. Keep it out of the game's chat input.
	return menu.consumeEditorKey(msg, wParam, lParam);
}

LRESULT CALLBACK Chat::SampWindowProc(const decltype(mSampWindow)& hook, HWND hwnd, UINT msg, WPARAM key, LPARAM flags)
{
	if (hwnd == getGameHWND() && handleWindowMessage(hwnd, msg, key, flags)) return TRUE;
	return hook.call_trampoline(hwnd, msg, key, flags);
}

LRESULT CALLBACK Chat::OnWndProc(HWND hwnd, UINT msg, WPARAM key, LPARAM flags, UINT_PTR, DWORD_PTR)
{
	if (handleWindowMessage(hwnd, msg, key, flags)) return TRUE;
	return DefSubclassProc(hwnd, msg, key, flags);
}

std::optional<HRESULT> Chat::OnPresent(const decltype(mOnPresentHook)& hook, IDirect3DDevice9* pDevice, const RECT*, const RECT*, HWND, const RGNDATA*) {
	auto& menu = Menu::getInstance();
	D3DDEVICE_CREATION_PARAMETERS creation{};
	if (FAILED(pDevice->GetCreationParameters(&creation)) || !creation.hFocusWindow) return std::nullopt;
	getInstance().mGameWindow = creation.hFocusWindow;
	InitializeSamp();
	if (!SAMPGetAddress(SAMP_ADDRESS_CHAT_RENDER) || !getInstance().pChat) return std::nullopt;

	// Exactly one window route, even when another plugin initialized first.
	if (!getInstance().mNativeMessages)
		getInstance().mWindowMessages.attach(creation.hFocusWindow);
	if (!menu.imguiInited) {
		ImGui::CreateContext();
		ImGui_ImplWin32_Init(getGameHWND());
		ImGui_ImplDX9_Init(pDevice);

		ImGui_ImplDX9_InvalidateDeviceObjects();
		ImGui_ImplDX9_CreateDeviceObjects();

		Menu::getInstance().RebuildFonts();

		menu.imguiInited = true;
	}

	if (menu.IsEditLineActive()) EditorInput::drain(editorMessage);
	ImGui_ImplDX9_NewFrame();
	ImGui_ImplWin32_NewFrame();
	POINT cursor{};
	const int mode = getSampCursorMode();
	const bool active = GetForegroundWindow() == getGameHWND() && mode >= 2 && mode <= 3 &&
		getInstance().pChat->m_nMode && !isGTAMenuActive() &&
		GetCursorPos(&cursor) && ScreenToClient(getGameHWND(), &cursor);
	const bool pressed = menu.updatePointer(active, cursor, (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0,
		(GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0);
	auto& io = ImGui::GetIO();
	const bool trickle = io.ConfigInputTrickleEventQueue;
	if (menu.finishKey) io.ConfigInputTrickleEventQueue = false;
	ImGui::NewFrame();
	io.ConfigInputTrickleEventQueue = trickle;
	updateMoveDrag();
	// Scrolling or receiving a message can move a row under a stationary mouse.
	if (active && selectRow(cursor) && pressed)
		menu.ShowPopup();

	menu.Render();
	if (menu.IsEditLineActive() && !EditorInput::start(getGameHWND()))
		menu.CloseEditLine();

	ImGui::EndFrame();
	ImGui::Render();
	ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());

	return std::nullopt;
}

std::optional<HRESULT> Chat::OnLost(const decltype(mOnResetHook)& hook, IDirect3DDevice9* pDevice, D3DPRESENT_PARAMETERS* parameters) {
	if (Menu::getInstance().imguiInited) ImGui_ImplDX9_InvalidateDeviceObjects();
	return std::nullopt;
}

void Chat::OnReset(const decltype(mOnResetHook)& hook, HRESULT& return_value, IDirect3DDevice9* pDevice, D3DPRESENT_PARAMETERS* parameters) {
	if (Menu::getInstance().imguiInited) ImGui_ImplDX9_InvalidateDeviceObjects();
}

void DrawRect(
	IDirect3DDevice9* device,
	float x1, float y1,
	float x2, float y2,
	D3DCOLOR color = D3DCOLOR_ARGB(255, 255, 0, 0))
{
	LineVertex v[8] =
	{
		{ x1, y1, 0.f, 1.f, color }, { x2, y1, 0.f, 1.f, color },
		{ x2, y1, 0.f, 1.f, color }, { x2, y2, 0.f, 1.f, color },
		{ x2, y2, 0.f, 1.f, color }, { x1, y2, 0.f, 1.f, color },
		{ x1, y2, 0.f, 1.f, color }, { x1, y1, 0.f, 1.f, color }
	};

	device->SetFVF(LINE_FVF);
	device->DrawPrimitiveUP(
		D3DPT_LINELIST,
		4,
		v,
		sizeof(LineVertex)
	);
}

void* __fastcall Chat::CChat__Render(const decltype(mChatRenderHook)& hook, void* ptr, void*)
{
	auto* chat = reinterpret_cast<CChat*>(ptr);
	auto& instance = getInstance();
	instance.pChat = chat;
	instance.mChatEntryManager.clear();
	return hook.call_trampoline(ptr, nullptr);
}

void* __fastcall Chat::CChat__Draw(const decltype(mChatDrawHook)& hook, void* ptr, void*)
{
	auto& instance = getInstance();
	auto* chat = reinterpret_cast<CChat*>(ptr);
	instance.pChat = chat;
	movePosition(0, 0); // Keep a saved position reachable after resolution changes.

	const auto renderToSurface = chat->m_bRenderToSurface;
	if (instance.mOffsetX || instance.mOffsetY) chat->m_bRenderToSurface = 0;
	const auto result = hook.call_trampoline(ptr, nullptr);
	chat->m_bRenderToSurface = renderToSurface;
	relocateDialog(); // The shared dialog is drawn after CChat::Draw.
	return result;
}

void* __fastcall Chat::CInput__Open(const decltype(mInputOpenHook)& hook, void* ptr, void*)
{
	getInstance().mInput = ptr;
	const auto result = hook.call_trampoline(ptr, nullptr);
	relocateDialog();
	return result;
}

int __fastcall Chat::CChat__RenderEntry(const decltype(mChatRenderEntryHook)& hook, void* ptr, void*, const char* src, CRect rect, uint32_t color)
{
	auto& instance = getInstance();
	auto* chat = reinterpret_cast<CChat*>(ptr);
	instance.mChatEntryManager.observeDraw(*chat, src, rect, instance.mOffsetX, instance.mOffsetY);
	if (!(chat->m_bRenderToSurface && chat->pad_[1]))
	{
		rect.x1 += instance.mOffsetX;
		rect.x2 += instance.mOffsetX;
		rect.y1 += instance.mOffsetY;
		rect.y2 += instance.mOffsetY;
	}
	return hook.call_trampoline(ptr, nullptr, src, rect, color);
}

void __fastcall Chat::CChat__AddEntry(const decltype(mChatAddEntryHook)& hook, void* ptr, void*, int nType, const char* szText, const char* szPrefix, D3DCOLOR textColor, D3DCOLOR prefixColor)
{
	auto& mSelected = getInstance().mSelectedEntry;
	if (mSelected > -1) mSelected--;

	return hook.call_trampoline(ptr, nullptr, nType, szText, szPrefix, textColor, prefixColor);
}

int __fastcall Chat::CChat__RecalcFontSize(const decltype(mChatRecalcFontSizeHook)& hook, void* ptr, void*)
{
	const auto result = hook.call_trampoline(ptr, nullptr);
	Menu::getInstance().RebuildFonts();
	return result;
}
