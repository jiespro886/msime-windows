#pragma once
#include "wubi_quick_word.h"
#include <string>

namespace WubiQuickWord
{
constexpr unsigned RecentLifetimeMs = 60000;
inline size_t Previous(const std::wstring &text, size_t end)
{
    if (!end) return 0;
    --end;
    return end && text[end] >= 0xdc00 && text[end] <= 0xdfff ? end - 1 : end;
}
inline size_t Next(const std::wstring &text, size_t pos)
{
    if (pos >= text.size()) return text.size();
    return pos + ((text[pos] >= 0xd800 && text[pos] <= 0xdbff) ? 2 : 1);
}
inline size_t LastTwo(const std::wstring &text) { return Previous(text, Previous(text, text.size())); }
inline void Append(std::wstring &buffer, const std::wstring &commit)
{
    if (commit.size() > MaxUnits || !Valid(commit.data(), static_cast<unsigned>(commit.size()), 1))
    {
        buffer.clear();
        return;
    }
    buffer += commit;
    size_t pos = 0;
    while (buffer.size() - pos > MaxUnits) pos = Next(buffer, pos);
    buffer.erase(0, pos);
}
}
