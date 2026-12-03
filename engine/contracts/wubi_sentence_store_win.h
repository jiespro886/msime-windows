#pragma once
#include "wubi_habit_store_win.h"
#include "wubi_sentence_model.h"
#include <string>
namespace WubiSentence
{
inline constexpr wchar_t Path[] = L"Software\\MetasequoiaIME\\LocalWubiPairsV1\\Sentences";
inline unsigned Hour()
{
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    return unsigned(((static_cast<unsigned long long>(ft.dwHighDateTime)<<32) | ft.dwLowDateTime)/36000000000ULL);
}
inline bool Read(const wchar_t *app, Batch &b)
{
    DWORD len = sizeof(b);
    auto rc = RegGetValueW(HKEY_CURRENT_USER, Path, app, RRF_RT_REG_BINARY, nullptr, &b, &len);
    return rc == ERROR_FILE_NOT_FOUND || rc == ERROR_PATH_NOT_FOUND || (rc == ERROR_SUCCESS && len == sizeof(b));
}
inline std::wstring Display(const Sentence &s)
{
    unsigned n = 0;
    while (n <= Limit && s.text[n]) ++n;
    if (!Make(s.text, n).text[0]) return {};
    return std::wstring(s.text, s.text+n);
}
inline Sentence Observe(const std::wstring &app, Sentence from, Sentence to, Sentence query)
{
    WubiHabit::StoreLock lock;
    Batch b{};
    if (!lock.owned || app.empty() || !Read(app.c_str(), b)) return {};
    auto now = Hour();
    if (from.text[0] && to.text[0])
    {
        Record(b, from, to, now);
        RegSetKeyValueW(HKEY_CURRENT_USER, Path, app.c_str(), REG_BINARY, &b, sizeof(b));
    }
    return Predict(b, query, now);
}
template<class F> void Visit(F visit)
{
    WubiHabit::StoreLock lock;
    HKEY h{};
    if (!lock.owned || RegOpenKeyExW(HKEY_CURRENT_USER, Path, 0, KEY_QUERY_VALUE, &h) != ERROR_SUCCESS) return;
    for (DWORD i = 0;; ++i)
    {
        wchar_t app[260]{};
        DWORD n = ARRAYSIZE(app);
        if (RegEnumValueW(h, i, app, &n, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        Batch b{};
        if (Read(app, b)) visit(app, b);
    }
    RegCloseKey(h);
}
}
