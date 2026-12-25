#pragma once

#include <windows.h>
#include <string>

// ImGui owns UTF-8. Only the original SA-MP history fields use narrow text.
struct ChatEncoding
{
    static std::string convertToUTF8(const std::string& field, UINT page = GetACP())
    {
        return convert(field, page, CP_UTF8);
    }

    static std::string convertFromUTF8(const std::string& text, UINT page = GetACP())
    {
        return convert(text, CP_UTF8, page);
    }

private:
    static std::string convert(const std::string& text, UINT from, UINT to)
    {
        if (text.empty()) return {};
        const int length = static_cast<int>(text.size());
        const DWORD flags = from == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0;
        const int count = MultiByteToWideChar(from, flags, text.data(), length, nullptr, 0);
        if (!count) return {};
        std::wstring wide(count, 0);
        if (!MultiByteToWideChar(from, flags, text.data(), length, wide.data(), count)) return {};
        const DWORD options = to == CP_UTF8 ? 0 : WC_NO_BEST_FIT_CHARS;
        BOOL substituted = FALSE;
        auto usedDefault = to == CP_UTF8 ? nullptr : &substituted;
        const int size = WideCharToMultiByte(to, options, wide.data(), count, nullptr, 0, nullptr, usedDefault);
        if (!size || substituted) return {};
        std::string result(size, 0);
        if (!WideCharToMultiByte(to, options, wide.data(), count, result.data(), size, nullptr, usedDefault)
            || substituted) return {};
        return result;
    }
};
