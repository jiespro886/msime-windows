#pragma once
#include <windows.h>
#include <string>
#include "../../../engine/contracts/wubi_quick_word.h"

namespace QuickWordNativeEdit
{
enum class Result { NotApplicable, Empty, Invalid, Unavailable, Selected };

// The classic Notepad document is an ordinary multiline Unicode EDIT. Do not
// infer that any other application's EDIT (or any RichEdit) is non-sensitive.
inline bool IsNotepadDocument(HWND edit)
{
    wchar_t cls[32]{}, root[32]{}, exe[MAX_PATH]{}, windows[MAX_PATH]{}, system[MAX_PATH]{};
    DWORD pid = 0;
    const HWND frame = GetAncestor(edit, GA_ROOT);
    if (!edit || GetWindowThreadProcessId(edit, &pid) != GetCurrentThreadId() || pid != GetCurrentProcessId() ||
        frame != GetForegroundWindow() || !IsWindowUnicode(edit) || GetDlgCtrlID(edit) != 15 ||
        !GetClassNameW(edit, cls, 32) || _wcsicmp(cls, L"Edit") ||
        !GetClassNameW(frame, root, 32) || _wcsicmp(root, L"Notepad")) return false;
    const auto style = GetWindowLongPtrW(edit, GWL_STYLE);
    if (!(style & ES_MULTILINE) || (style & ES_PASSWORD) || SendMessageW(edit, EM_GETPASSWORDCHAR, 0, 0)) return false;
    auto n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!n || n >= MAX_PATH || !GetWindowsDirectoryW(windows, MAX_PATH) ||
        !GetSystemDirectoryW(system, MAX_PATH)) return false;
    for (const auto &dir : {std::wstring(system), std::wstring(windows), std::wstring(windows) + L"\\SysWOW64"})
        if (!_wcsicmp(exe, (dir + L"\\notepad.exe").c_str())) return true;
    return false;
}

inline Result ReadSelection(HWND edit, std::wstring &word)
{
    word.clear();
    DWORD from = 0, to = 0;
    SendMessageW(edit, EM_GETSEL, reinterpret_cast<WPARAM>(&from), reinterpret_cast<LPARAM>(&to));
    if (to <= from) return Result::Empty;
    if (to - from > WubiQuickWord::MaxUnits) return Result::Invalid;
    // EM_GETHANDLE returns the control-owned local allocation in this process.
    // Inspect only the selected slice; never copy the document or open the clipboard.
    const auto handle = reinterpret_cast<HLOCAL>(SendMessageW(edit, EM_GETHANDLE, 0, 0));
    if (!handle || to > LocalSize(handle) / sizeof(wchar_t)) return Result::Unavailable;
    const auto *data = static_cast<const wchar_t *>(LocalLock(handle));
    if (!data) return Result::Unavailable;
    const bool valid = WubiQuickWord::Valid(data + from, to - from);
    if (valid) word.assign(data + from, to - from);
    LocalUnlock(handle);
    return valid ? Result::Selected : Result::Invalid;
}

inline Result Read(HWND edit, std::wstring &word)
{
    return IsNotepadDocument(edit) ? ReadSelection(edit, word) : Result::NotApplicable;
}
}
