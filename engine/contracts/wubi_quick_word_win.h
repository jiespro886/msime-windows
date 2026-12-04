#pragma once
#include "wubi_quick_word.h"
#include <windows.h>
#include <string>
#include <vector>

namespace WubiQuickWord
{
inline constexpr wchar_t Payload[] = L"MSIME_QUICK_WUBI_WORD";
inline bool Launch(const std::wstring &exe, const std::wstring &word, bool recent = false)
{
    if (!(recent && word.empty()) && (word.size() > MaxUnits || !Valid(word.data(), static_cast<unsigned>(word.size())))) return false;
    // Pass only the explicitly requested phrase in the child's private environment.
    // Do not modify the host environment or expose document text in process arguments.
    wchar_t *raw = GetEnvironmentStringsW();
    if (!raw) return false;
    const std::wstring key = std::wstring(Payload) + L"=";
    const std::wstring entry = key + word;
    std::vector<wchar_t> block;
    bool inserted = false;
    for (const wchar_t *p = raw; *p; p += wcslen(p) + 1)
    {
        if (!_wcsnicmp(p, key.c_str(), key.size())) continue;
        if (!inserted && _wcsicmp(p, entry.c_str()) > 0)
        {
            block.insert(block.end(), entry.c_str(), entry.c_str() + entry.size() + 1);
            inserted = true;
        }
        block.insert(block.end(), p, p + wcslen(p) + 1);
    }
    FreeEnvironmentStringsW(raw);
    if (!inserted) block.insert(block.end(), entry.c_str(), entry.c_str() + entry.size() + 1);
    block.push_back(0);
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    std::wstring args = L"\"" + exe + (recent ? L"\" --quick-wubi-recent" : L"\" --quick-wubi-word");
    const auto dir = exe.substr(0, exe.find_last_of(L"\\/"));
    if (!CreateProcessW(exe.c_str(), args.data(), nullptr, nullptr, FALSE, CREATE_UNICODE_ENVIRONMENT,
                        block.data(), dir.c_str(), &si, &pi)) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
}
